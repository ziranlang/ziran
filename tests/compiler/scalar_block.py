"""Exercise short typed expressions, entry adapters and full graph analysis."""
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HOST = ROOT / 'build/ziran-compile'
SOURCE = '''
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
  return mix(x,y) != 91 || relay(y,x) != 91 || folded(x) != x ||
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
            'repeated': ['const', 'add', 'mul', 'return'],
            'collide': ['const', 'add', 'const', 'add', 'mul', 'return'],
            'folded': ['return'],
            'relay': ['call', 'return'],
        }
        for name, ops in expected.items():
            rows = [[op['op'] for op in fn['blocks'][0]['instructions']]
                    for fn in functions if fn['name'] == name and len(fn['blocks']) == 1]
            assert ops in rows, (name, rows)
            if name == 'mix':
                assert ['convert', 'convert', 'call', 'convert', 'return'] in rows, rows
        print('PASS scalar results, type adapters, direct calls, folding and expression reuse')


if __name__ == '__main__':
    main()
