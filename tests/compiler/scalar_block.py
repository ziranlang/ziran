"""Exercise short typed expressions, entry adapters and full graph analysis."""
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HOST = ROOT / 'build/ziran-compile'
SOURCE = '''
unsigned invert(unsigned x) { return ~x; }
int identity(int x) { return x; }
int shift(int x) { return x + 2; }
unsigned mix(unsigned x, unsigned y) { return (x ^ y) * 17u + 23u; }
unsigned folded(unsigned x) { return (x ^ 0u) + 0u; }
unsigned repeated(unsigned x) { return (x + 3u) * (x + 3u); }
unsigned collide(unsigned x) { return (x + 3u) * (x + 35u); }
unsigned choose(unsigned x, unsigned y) { return x > y ? x - y : y - x; }
double widen(unsigned x) { return (double)x; }
unsigned narrow(double x) { return (unsigned)x; }
unsigned relay(unsigned x, unsigned y) { return mix(x, y); }
int signed_word(double x) { return (int)x; }
double signed_real(int x) { return (double)x; }
int seven(int a, int b, int c, int d, int e, int f, int g) {
  return a + b + c + d + e + f + g;
}
int eight(int a, int b, int c, int d, int e, int f, int g, int h) {
  return seven(a,b,c,d,e,f,g) + h;
}
struct pair { int first, last; };
struct pair endpoints(int a, int b, int c, int d, int e, int f, int g) {
  return (struct pair){a, g};
}
int main(void) {
  volatile unsigned x = 7, y = 3;
  int (*short_call)(int,int,int,int,int,int,int) = seven;
  int (*long_call)(int,int,int,int,int,int,int,int) = eight;
  struct pair (*make)(int,int,int,int,int,int,int) = endpoints;
  struct pair p = make(-2,2,3,4,5,6,13);
  unsigned (*flip)(unsigned) = invert;
  int (*signed_call)(int) = identity;
  return flip(0xffffffffu) != 0 || invert(0) != 0xffffffffu ||
         signed_call(-2147483647-1) != -2147483647-1 || identity(-7) != -7 ||
         shift(3) != 5 || shift(-4) != -2 || mix(x,y) != 91 || relay(y,x) != 91 || folded(x) != x ||
         repeated(x) != 100 || collide(x) != 420 ||
         choose(x,y) != 4 || choose(y,x) != 4 ||
         short_call(1,2,3,4,5,6,7) != 28 || long_call(1,2,3,4,5,6,7,8) != 36 ||
         p.first != -2 || p.last != 13 || signed_word(-42.5) != -42 ||
         signed_real(-2147483647-1) != -2147483648.0 ||
         widen(0xffffffffu) != 4294967295.0 || narrow(42.5) != 42;
}
'''


def main():
    with tempfile.TemporaryDirectory() as tmp:
        source, image = Path(tmp) / 'scalar.c', Path(tmp) / 'scalar.zx'
        source.write_text(SOURCE)
        subprocess.run([HOST, 'build', source, '--target', 'zx', '-o', image], cwd=ROOT, check=True)
        subprocess.run([ROOT / 'spec/zx-spec/build/zx01-check', image], cwd=ROOT, check=True)
        subprocess.run([HOST, 'run', image], cwd=ROOT, check=True)
        graph = json.loads(subprocess.check_output([HOST, 'inspect', image, '--graph'], cwd=ROOT))
        functions = graph['graph']['functions']
        expected = {
            'mix': ['xor', 'const', 'mul', 'const', 'add', 'return'],
            'repeated': ['convert', 'const', 'add', 'mul', 'convert', 'return'],
            'collide': ['convert', 'const', 'add', 'const', 'add', 'mul', 'convert', 'return'],
            'folded': ['convert', 'convert', 'return'],
            'relay': ['call', 'return'],
        }
        for name, ops in expected.items():
            rows = [[op['op'] for op in fn['blocks'][0]['instructions']]
                    for fn in functions if fn['name'] == name and len(fn['blocks']) == 1]
            assert ops in rows, (name, rows)
            if name == 'mix':
                assert ['convert', 'convert', 'call', 'convert', 'return'] in rows, rows
        names = [fn['name'] for fn in functions]
        for name in ('folded', 'repeated', 'collide', 'identity', 'invert'):
            assert names.count(name) == 1, (name, names.count(name))
        assert names.count('shift') == 2, names.count('shift')
        library = Path(tmp) / 'words.c'
        library.write_text('int signed_id(int x) { return x; }\n'
                           'unsigned unsigned_id(unsigned x) { return x; }\n')
        script, imported = Path(tmp) / 'caller.ts', Path(tmp) / 'caller.zx'
        script.write_text('import {signed_id, unsigned_id} from "./words.c";\n'
                          'import {print} from "ziran";\n'
                          'export function main() { print(signed_id(-42.75), '
                          'unsigned_id(4294967295.5), unsigned_id(0.75)); }\n')
        subprocess.run([HOST, 'build', script, '--target', 'zx', '-o', imported], cwd=ROOT, check=True)
        subprocess.run([ROOT / 'spec/zx-spec/build/zx01-check', imported], cwd=ROOT, check=True)
        result = subprocess.check_output([ROOT / 'build/zx-core', imported], cwd=ROOT)
        assert result == b'-42 4294967295 0\n', result
        other, linked = Path(tmp) / 'other.c', Path(tmp) / 'linked.zx'
        other.write_text('extern unsigned unsigned_id(unsigned);\n'
                         'extern int signed_id(int);\n'
                         'int main(void) { return unsigned_id(0xffffffffu) != 0xffffffffu || '
                         'signed_id(-12) != -12; }\n')
        subprocess.run([HOST, 'build', other, library, '--target', 'zx', '-o', linked],
                       cwd=ROOT, check=True)
        subprocess.run([ROOT / 'build/zx-core', linked], cwd=ROOT, check=True)
        script.write_text('import {unsigned_id} from "./words.c";\n'
                          'import {print} from "ziran";\n'
                          'export function main() { print(unsigned_id(4294967296)); }\n')
        overflow = Path(tmp) / 'overflow.zx'
        subprocess.run([HOST, 'build', script, '--target', 'zx', '-o', overflow], cwd=ROOT, check=True)
        error = subprocess.run([ROOT / 'build/zx-core', overflow], cwd=ROOT,
                               capture_output=True, text=True)
        assert error.returncode and 'out of range integer conversion' in error.stderr, error
        print('PASS scalar results, type adapters, direct calls, folding and expression reuse')


if __name__ == '__main__':
    main()
