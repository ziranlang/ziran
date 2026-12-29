"""A discarded const table should not retain private or drop shared strings."""

from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(*args):
    return subprocess.check_output(args, cwd=ROOT, timeout=60)


def main():
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        source, image = work / 'main.c', work / 'main.zx'
        (work / 'names.c').write_text('''
#include <zx.h>
static const char *const left[] = {"left-only", "shared-table", "left-tail", "shared-global", "shared-table"};
static const char *const right[] = {"right-only", "shared-table", "right-tail", "shared-global", "shared-table"};
static const char *global = "shared-global";
static zx_value first(zx_value i) { return zxv_string(left[(int)zxv_as_number(i)]); }
static zx_value second(zx_value i) { return zxv_string(right[(int)zxv_as_number(i)]); }
static zx_value other(zx_value i) { return zxv_string(global); }
static void zx_module_init(void) {
  zxv_export("first", zxv_callback(first));
  zxv_export("second", zxv_callback(second));
  zxv_export("other", zxv_callback(other));
}
''')
        for member, expected in [('first', 'left-only'), ('second', 'right-only'),
                                 ('other', 'shared-global')]:
            source.write_text('''
#include <zx.h>
#include <stdio.h>
int main(void) {
  zx_value fn = zxv_import("./names.c", "MEMBER");
  for (int i = 0; i < 5; i++) puts(zxv_utf8(zxv_call1(fn, zxv_number(i))));
  return 0;
}
'''.replace('MEMBER', member))
            run(ROOT / 'build/ziran-compile', 'build', source, '-o', image)
            run(ROOT / 'spec/zx-spec/build/zx01-check', image)
            lines = run(ROOT / 'build/zx-core', image).decode().splitlines()
            tail = 'left-tail' if member == 'first' else 'right-tail'
            wanted = ([expected] * 5 if member == 'other' else
                      [expected, 'shared-table', tail, 'shared-global', 'shared-table'])
            assert lines == wanted, (member, lines)
            data = image.read_bytes()
            for literal in ('left-only', 'right-only', 'left-tail', 'right-tail',
                            'shared-table', 'shared-global'):
                assert (literal.encode() in data) == (literal in lines), (member, literal)
        print('C99 table literal reachability passed')


if __name__ == '__main__':
    main()
