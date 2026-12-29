"""Verify packed static tables with nullable pointers and integer flag expressions."""
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HOST = ROOT / 'build/ziran-compile'


def source():
    rows = []
    pointers = []
    for i in range(64):
        left = 'NULL' if i % 2 else '"alpha"'
        right = '0' if i % 3 else '"beta"'
        rows.append(f'  {{{left}, First | Last, {right}, {i - 32}}},')
        pointers.append(left)
    text = [r'"a\0z"', '"12345678"'] * 24
    return '''#include <stddef.h>
enum { First = 1, Last = 256 };
struct row { const char *left; unsigned flags; const char *right; int value; };
static const struct row rows[] = {
''' + '\n'.join(rows) + '''
};
static const char *names[] = {''' + ', '.join(pointers) + '''};
static const char text[][8] = {''' + ', '.join(text) + '''};
int main(void) {
  for (int i = 0; i < 48; i += 2) {
    if (text[i][1] || text[i][2] != 'z' || text[i][7] || text[i+1][7] != '8') return 5;
  }
  for (int i = 0; i < 64; i++) {
    const struct row *p = rows + i;
    if (p->flags != 257 || p->value != i - 32) return 1;
    if (i % 2 ? p->left != NULL : !p->left || p->left[4] != 'a') return 2;
    if (i % 3 ? p->right != NULL : !p->right || p->right[0] != 'b') return 3;
    if (i % 2 ? names[i] != NULL : !names[i] || names[i][1] != 'l') return 4;
  }
  names[0] = names[1];
  return names[0] != NULL || !rows[0].left;
}
'''


def main():
    with tempfile.TemporaryDirectory() as tmp:
        src, image = Path(tmp) / 'rows.c', Path(tmp) / 'rows.zx'
        src.write_text(source())
        subprocess.run([HOST, 'build', src, '--target', 'zx', '-o', image], cwd=ROOT, check=True)
        subprocess.run([ROOT / 'spec/zx-spec/build/zx01-check', image], cwd=ROOT, check=True)
        subprocess.run([ROOT / 'build/zx-core', image], cwd=ROOT, check=True)
        graph = json.loads(subprocess.check_output([HOST, 'inspect', image, '--graph'], cwd=ROOT))
        ops = [op['op'] for fn in graph['graph']['functions'] if fn['name'] == '__c_init'
               for block in fn['blocks'] for op in block['instructions']]
        assert ops.count('store') == 3, ops.count('store')
        assert ops.count('memory') < 12, ops.count('memory')
        sparse = Path(tmp) / 'sparse.zx'
        src.write_text('static char t[2][65536] = {"x", "y"};\n'
                       "int main(void) { return t[1][0] != 'y' || t[0][65535]; }\n")
        subprocess.run([HOST, 'build', src, '--target', 'zx', '-o', sparse], cwd=ROOT, check=True)
        subprocess.run([ROOT / 'build/zx-core', sparse], cwd=ROOT, check=True)
        assert sparse.stat().st_size < 65536, sparse.stat().st_size
        src.write_text('static char t[2][128] = {"x", "' + 'y' * 129 + '"};\n'
                       'int main(void) { return t[1][0]; }\n')
        result = subprocess.run([HOST, 'build', src, '--target', 'zx', '-o', Path(tmp) / 'bad.zx'],
                                cwd=ROOT, capture_output=True, text=True)
        assert result.returncode and 'string initializer exceeds the array' in result.stderr, result
        print('PASS string tables, null pointers, integer flags and one relocation per column')


if __name__ == '__main__':
    main()
