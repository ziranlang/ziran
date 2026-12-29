"""Scalar statements can reuse temporaries without a separate block per expression."""
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HOST = ROOT / 'build/ziran-compile'


def source():
    statements = []
    value = 0x80000000
    for i in range(96):
        statements.append(f'  x = rotate(x) ^ {i}u;;')
        value = (((value << 1) | (value >> 31)) ^ i) & 0xffffffff
    return '''
unsigned flip(unsigned x) { return ~x; }
unsigned increment(unsigned x) { return x + 1u; }
int negative(int x) { return -x; }
int plus(int x) { return x + 1; }
unsigned high(unsigned x) { return x | 0x80000000u; }
int sign(int x) { return x < 0; }
double fraction(double x) { return x + 0.75; }
unsigned pair(unsigned x) {
  x = flip(x);
  x = increment(x);
  return x;
}
int signed_pair(int x) {
  x = negative(x);
  x = plus(x);
  return x;
}
int mixed(unsigned x) {
  x = high(x);
  x = sign((int)x);
  return x;
}
unsigned preserve(unsigned x) { return ~x; }
unsigned check(unsigned x) { return x ^ 3u; }
int both(unsigned x) {
  unsigned y;
  x = preserve(x);
  y = check(x);
  return x == 0xfffffffeu && y == 0xfffffffdu;
}
unsigned before(unsigned x) { return x + 7u; }
unsigned after(unsigned x) { return x + 5u; }
unsigned branch(unsigned x) {
  if (x) x = before(x);
  x = after(x);
  return x;
}
double truncated(double x) { return (double)(int)fraction(x); }
unsigned rotate(unsigned x) { return (x << 1) | (x >> 31); }
volatile unsigned start = 0x80000000u;
unsigned run(unsigned x) {
''' + '\n'.join(statements) + '''
  return x;
}
int main(void) {
  unsigned x = start;
  unsigned (*fn)(unsigned) = rotate;
  for (int i = 0; i < 2; i++) {
    if (i) x = fn(x);
    else x = rotate(x);
    x ^= 7;
  }
  if (pair(1u) != 0xffffffffu || signed_pair(7) != -6 || !mixed(1u)) return 2;
  if (!both(1u) || branch(0) != 5 || branch(1) != 13) return 4;
  if (truncated(1.5) != 2.0 || truncated(-2.5) != -1.0) return 3;
  return x != 11u || run(start) != ''' + str(value) + '''u;
}
'''


def main():
    with tempfile.TemporaryDirectory() as tmp:
        src, image = Path(tmp) / 'scratch.c', Path(tmp) / 'scratch.zx'
        src.write_text(source())
        subprocess.run([HOST, 'build', src, '--target', 'zx', '-o', image], cwd=ROOT, check=True)
        subprocess.run([ROOT / 'spec/zx-spec/build/zx01-check', image], cwd=ROOT, check=True)
        subprocess.run([ROOT / 'build/zx-core', image], cwd=ROOT, check=True)
        graph = json.loads(subprocess.check_output([HOST, 'inspect', image, '--graph'], cwd=ROOT))
        bodies = [[op['op'] for block in fn['blocks'] for op in block['instructions']]
                  for fn in graph['graph']['functions'] if fn['name'] == 'run']
        body = max(bodies, key=len)
        assert body.count('call') == 96, body.count('call')
        assert 0 < body.count('scope.exit') < 10, body.count('scope.exit')
        for name in ('pair', 'signed_pair'):
            rows = [[op['op'] for block in fn['blocks'] for op in block['instructions']]
                    for fn in graph['graph']['functions'] if fn['name'] == name]
            chain = next(row for row in rows if row.count('call') == 2)
            assert chain.count('convert') == 2, (name, chain)
        print('PASS bounded scalar reuse, indirect calls and signed and unsigned conversions')


if __name__ == '__main__':
    main()
