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
        print('PASS scalar temporary reuse, periodic scope exits and indirect calls in a loop')


if __name__ == '__main__':
    main()
