#!/usr/bin/env python3
"""Check the C99 source, image graph, independent verifier and saved-image output."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'

# A rejected arm can still have an incoming edge from a goto or a switch.
BRANCHES = r'''
#include <stdio.h>
static int observations;
static int observe(void) { return ++observations; }
static int unused(void) { return printf("floating point: %.6f", 7.25); }
static int choose(int n) {
  switch (n) {
    if (0) case 3: return 17;
    default: return 9;
  }
}
int main(void) {
  if (sizeof(unsigned char) != 1u) return unused();
  if ((unsigned char)257 == 1 && -1 < 0) observations = 2;
  else return unused();
  if ((-1 < 1u)) return unused();
  if (observe() == 3) observations++;
  if (0 && observe()) return 4;
  goto entered;
  if (0) entered: observations += choose(3);
  printf("%d %d\n", observations, choose(8));
  return 0;
}
'''
PLAIN = r'''
#include <stdio.h>
#include <limits.h>
static int calls;
static int once(void) { calls++; return -12; }
int main(void) {
  static const char decimal[] = "%u\n";
  int n = printf("%d %i %u %o %x %X %% %c %s\n", INT_MIN, once(), UINT_MAX,
                 077u, 0xabcdu, 0xabcdu, 'Q', "string");
  printf("%s|%d|%d|%u|%u\n", "", n, calls, 0u, 17u);
  printf(decimal, 345u);
  printf("%c%c%s\n", 0, 255, "\302\242");
  printf("end\n\0%f");
  return 0;
}
'''
SHARED = r'''
#include <stdio.h>
int main(void) {
  char s[25];
  int n = snprintf(s, sizeof s, "%08x", 27u);
  printf("%d %s\n", n, s);
  return 0;
}
'''
ORIENTED = r'''
#include <stdio.h>
#include <wchar.h>
int main(void) {
  if (fwide(stdout, 1) <= 0) return 1;
  if (printf("%d", -1) >= 0) return 2;
  if (printf("%s", "abc") >= 0) return 3;
  return 0;
}
'''
RUNTIME = r'''
#include <stdio.h>
int main(void) {
  char text[] = "%c\n";
  text[1] = 'd';
  printf(text, 17);
  return 0;
}
'''
MIXED = r'''
#include <stdio.h>
int main(void) {
  char format[] = "%u\n";
  printf("%u\n", 1024u);
  format[1] = 'x';
  printf(format, 1024u);
  printf("%03d %.2f\n", 4, 3.25);
  return 0;
}
'''
INDIRECT = r'''
#include <stdio.h>
int main(void) {
  int (*write)(const char *, ...) = printf;
  printf("%u\n", 8u);
  write("%04u\n", 10u);
  return 0;
}
'''
POINTERS = r'''
#include <stdio.h>
static int direct(int x) { return x * 3; }
static int address(int x) { return direct(x) + 1; }
static int (*saved)(int) = address;
static int select_value(int (*fn)(int), int x) { return fn(x) + direct(x); }
int main(void) {
  printf("%d %d\n", select_value(saved, 4), address(7));
  return 0;
}
'''


def run(*cmd):
    process = subprocess.run(cmd, cwd=ROOT, capture_output=True, timeout=60)
    if process.returncode:
        raise AssertionError((cmd, process.returncode, process.stderr[-1500:]))
    return process.stdout


def main():
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / 'program.c'
        image, native = src.with_suffix('.zx'), src.with_suffix('.native')
        for name, code, plain in [('branches', BRANCHES, True), ('plain', PLAIN, True),
                                  ('oriented', ORIENTED, True), ('runtime', RUNTIME, False),
                                  ('mixed', MIXED, False), ('shared', SHARED, False),
                                  ('indirect', INDIRECT, False), ('pointers', POINTERS, True)]:
            src.write_text(code)
            run(os.environ.get('CC', 'cc'), '-std=c99', '-O2', '-fno-builtin', src, '-o', native)
            expected = run(native)
            run(COMPILER, 'encode', src, '-o', image)
            run(ROOT / 'spec/zx-spec/build/zx01-check', image)
            actual = run(ROOT / 'build/zx-core', image)
            assert actual == expected, (name, actual, expected)
            graph = json.loads(run(COMPILER, 'inspect', image, '--graph'))['graph']
            symbols = {f['name'] for f in graph['functions']}
            assert not symbols.intersection({'__c_value_bind', '__c_value_callback',
                                             '__c_value_partial', '__c_value_forward',
                                             '__c_bind_method'}), (name, symbols)
            assert 'unused' not in symbols, (name, symbols)
            assert ('__print' in symbols) != plain, (name, symbols)
            assert ('__c_fixed_digits' in symbols) != plain, (name, symbols)
            assert ('__c_printf_plain' in symbols) == plain, (name, symbols)
            if name == 'pointers':
                names = [f['name'] for f in graph['functions']]
                assert names.count('direct') == 1 and names.count('address') == 2, names
            print(f'PASS {name}: {image.stat().st_size} bytes, {len(symbols)} symbols, output {actual!r}')

        for kind, construct, body in [('zxv_bind', '__c_value_bind', '__c_value_callback'),
                                      ('zxv_bind_method', '__c_bind_method', '<lambda>'),
                                      ('zx_bind', '__c_value_partial', '__c_value_forward')]:
            src.write_text('''
#include <zx.h>
static Value first(Value context, Value args) { return context; }
int main(void) {
  Value fn = FACTORY(first, zxv_number(7));
  return zxv_as_number(zxv_call1(fn, zxv_null())) != 7;
}
'''.replace('FACTORY', kind))
            run(COMPILER, 'encode', src, '-o', image)
            run(ROOT / 'spec/zx-spec/build/zx01-check', image)
            run(ROOT / 'build/zx-core', image)
            graph = json.loads(run(COMPILER, 'inspect', image, '--graph'))['graph']
            names = {f['name'] for f in graph['functions']}
            callbacks = {s for s in names if s.startswith('__c_value_') or
                         s in ('__c_bind_method', '<lambda>')}
            assert callbacks == {construct, body}, (kind, callbacks)
            print(f'PASS {kind}: only {construct} and {body}')

        # A re-export reads another module's slot without running code, so
        # only the member a program reads is linked.
        (Path(tmp) / 'lib.c').write_text('''
#include <zx.h>
Value used_member(void) { return zx_list("used"); }
Value unused_member(void) { return zx_list("unused"); }
''')
        (Path(tmp) / 'index.c').write_text('''
#include <zx.h>
static void zx_module_init(void) {
  zxv_export("used", zxv_import("./lib.c", "used_member"));
  zxv_export("unused", zxv_import("./lib.c", "unused_member"));
}
''')
        src.write_text('''
#include <zx.h>
int main(void) {
  return zx_length(zx_call(zx_import("./index.c", "used"))) != 1;
}
''')
        run(COMPILER, 'encode', src, '-o', image)
        run(ROOT / 'spec/zx-spec/build/zx01-check', image)
        run(ROOT / 'build/zx-core', image)
        names = {f['name'] for f in
                 json.loads(run(COMPILER, 'inspect', image, '--graph'))['graph']['functions']}
        assert 'used_member' in names and 'unused_member' not in names, names
        print('PASS re-export links only the member read')

        # Elements, signals and bindings are the builtins JSX lowers to; string
        # literals passed as values never reach linear memory.
        view = Path(tmp) / 'view'
        view.mkdir()
        (view / 'main.c').write_text('''
#include <zx.h>
static Value label(Value count) { return zx_get(count, "value"); }
Value zx_view(void) {
  Value count = zx_signal(0);
  return zx_element("window", zx_props("title", "view", "w", 200, "h", 100),
                    zx_list(zx_element("p", zx_props("color", "#fff"),
                                       zx_list("count: ", zx_binding(label, count)))));
}
''')
        (view / 'main.tsx').write_text('''import { signal } from "ziran";
const count = signal(0);
export default (
  <window title="view" w={200} h={100}>
    <p color="#fff">count: {count.value}</p>
  </window>
);
''')
        sizes = {}
        for entry in ('main.c', 'main.tsx'):
            out = view / (entry + '.zx')
            run(COMPILER, 'encode', view / entry, '-o', out)
            run(ROOT / 'spec/zx-spec/build/zx01-check', out)
            details = json.loads(run(COMPILER, 'inspect', out, '--details'))
            assert len(details['modules']) == 1, (entry, details['modules'])
            sizes[entry] = out.stat().st_size
        names = {f['name'] for f in json.loads(run(COMPILER, 'inspect', view / 'main.c.zx',
                                                     '--details'))['functionTable']}
        assert names == {'zx_view', 'label', '__c_init', '__c_value_partial',
                         '__c_value_forward'}, names
        print(f'PASS native C view {sizes["main.c"]} bytes, TSX {sizes["main.tsx"]} bytes')

        for statement, diagnostic in [('return absent;', b'absent'), ('goto missing;', b'missing'),
                                      ('break;', b'break'), ('continue;', b'continue')]:
            src.write_text('int main(void) { if (0) { ' + statement + ' } return 0; }\n')
            bad = subprocess.run([COMPILER, 'encode', src, '-o', image], cwd=ROOT,
                                 capture_output=True, timeout=60)
            assert bad.returncode and diagnostic in bad.stderr, (statement, bad.stderr)
        print('PASS invalid names, goto, break and continue still diagnosed in dead arms')


if __name__ == '__main__':
    main()
