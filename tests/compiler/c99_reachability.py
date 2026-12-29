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
# Statements print piece by piece. Arguments still run first and in order.
PIECES = r'''
#include <stdio.h>
#include <limits.h>
static int calls;
static int next(const char *name) { printf("[%s]", name); return ++calls; }
static const char *word(int n) { puts(n ? "word" : "none"); return n ? "yes" : ""; }
int main(void) {
  int i = 5;
  printf("a%db%dc\n", i, next("one"));
  printf("%d\n", next("only"));
  printf("tail %s %d\n", word(1), i++);
  printf("%s|%s|\n", word(0), "");
  printf("%d %i %u %o %x %X %% %c%c\n", INT_MIN, INT_MAX, UINT_MAX, UINT_MAX,
         UINT_MAX, 0xabcdefu, 'Q', 0);
  printf("%u %x %o %d\n", 0u, 0u, 0u, 0);
  printf("%d %u %c\n", (short)-3, (unsigned char)200, (char)65);
  if (i == 6)
    printf("%d\n", i);
  else
    printf("wrong\n");
  for (i = 0; i < 3; i++)
    printf("%d%s", i, i < 2 ? "," : "\n");
  switch (i) {
  case 3: printf("%%"); printf(""); putchar(300); putchar('\n');
  }
  goto end;
end: printf("%s", "end\n");
  return 0;
}
'''
HANDLER = r'''
#include <stdio.h>
#include <stdlib.h>
static void last(void) { printf("%s\n", "last"); }
static void first(void) { puts("first"); }
int main(void) {
  atexit(last);
  atexit(first);
  printf("%d\n", 1);
  return 0;
}
'''
STREAM = r'''
#include <stdio.h>
int main(void) {
  printf("%d\n", 7);
  puts("put");
  if (fflush(stdout) || ferror(stdout)) return 1;
  fputs("same stream\n", stdout);
  return 0;
}
'''
# Literals that only static initializers use still get their bytes, before any
# initializer that reads them.
LITERALS = r'''
#include <stdio.h>
#include <string.h>
static const char *names[] = {"first", "second"};
static struct { const char *text; int length; } record = {"record", 6};
static const char *point(void) { static struct { char *a, *b; } l = {".", ""}; return l.a; }
int main(void) {
  puts(names[1]);
  puts(record.text);
  puts(point());
  return strlen(names[0]) != 5 || strlen(record.text) != (size_t)record.length;
}
'''


def run(*cmd):
    process = subprocess.run(cmd, cwd=ROOT, capture_output=True, timeout=60)
    if process.returncode:
        raise AssertionError((cmd, process.returncode, process.stderr[-1500:]))
    return process.stdout


def check_parent_initialization(work):
    # The string-to-number reader uses free(). Its lazy reference to the
    # shared allocation table in module.c must not put that module ahead
    # of the value parents needed by zxv_object() during initialization.
    (work / 'module.c').write_text('''#include <stdlib.h>
#include <zx.h>
static void zx_module_init(void) {
  zx_value record = zxv_object();
  zxv_set(record, zxv_string("input"), zxv_string("1.75e2"));
  zxv_export("record", record);
}
''')
    entry = work / 'entry.ts'
    entry.write_text('''import {print} from "ziran";
import {record} from "./module.c";
export function main(): void {
  print(String(Number(record.input)), record.hasOwnProperty("input"), record.toString());
}
''')
    image = work / 'parents.zx'
    run(COMPILER, 'encode', entry, '--sdk-from', ROOT, '-o', image)
    run(ROOT / 'spec/zx-spec/build/zx01-check', image)
    expected = b'175 true [object Object]\n'
    assert run(ROOT / 'build/ziran-run', image) == expected
    native = work / 'parents.native'
    run(COMPILER, 'build', image, '--target', 'native', '-o', native)
    assert run(native) == expected
    print('PASS C module initialization with shared allocation state and record parents')


def check_console_input(src, image):
    # FILE state is observable through pushback or an escaped function.
    for name, setup, read in [('direct', '', 'getchar()'),
                              ('pushback', 'if (ungetc(42, stdin) != 42 || getchar() != 42) return 1;', 'getchar()'),
                              ('indirect', 'int (*read_byte)(void) = getchar;', 'read_byte()')]:
        src.write_text(f"""#include <stdio.h>
int main(void) {{
  {setup}
  if ({read} != 255 || {read} != 0 || {read} != EOF || {read} != EOF) return 2;
  puts("done");
  return 0;
}}
""")
        run(COMPILER, 'encode', src, '-o', image)
        run(ROOT / 'spec/zx-spec/build/zx01-check', image)
        output = subprocess.check_output([ROOT / 'build/zx-core', image], input=bytes([255, 0]), timeout=10)
        assert output == b'done\n', name
        graph = json.loads(run(COMPILER, 'inspect', image, '--graph'))['graph']
        symbols = {f['name'] for f in graph['functions']}
        assert ('__c_read_byte' in symbols) == (name != 'direct'), (name, symbols)
        print(f'PASS console input {name}')


def main():
    with tempfile.TemporaryDirectory() as tmp:
        check_parent_initialization(Path(tmp))
        src = Path(tmp) / 'program.c'
        image, native = src.with_suffix('.zx'), src.with_suffix('.native')
        check_console_input(src, image)
        # The smallest console output each program can use.
        for name, code, output in [('branches', BRANCHES, None),
                                   ('plain', PLAIN, '__c_printf_direct'),
                                   ('oriented', ORIENTED, '__c_printf_plain'),
                                   ('runtime', RUNTIME, '__print'), ('mixed', MIXED, '__print'),
                                   ('shared', SHARED, '__print'),
                                   ('indirect', INDIRECT, '__print'), ('pointers', POINTERS, None),
                                   ('pieces', PIECES, None), ('handler', HANDLER, None),
                                   ('literals', LITERALS, None),
                                   ('stream', STREAM, '__c_printf_plain')]:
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
            formatters = symbols & {'__print', '__c_printf_plain', '__c_printf_direct'}
            assert formatters == ({output} if output else set()), (name, symbols)
            assert ('__c_fixed_digits' in symbols) == (output == '__print'), (name, symbols)
            stream = output in ('__print', '__c_printf_plain')
            assert ('__c_write_byte' in symbols) == stream, (name, symbols)
            handlers = '__c_run_exit_handlers' in symbols
            assert handlers == (name == 'handler'), (name, symbols)
            if name == 'pointers':
                names = [f['name'] for f in graph['functions']]
                # Every call of direct is inlined. The pointer needs a callable address.
                assert names.count('direct') == 0 and names.count('address') == 2, names
            print(f'PASS {name}: {image.stat().st_size} bytes, {len(symbols)} symbols, output {actual!r}')

        # The compiler makes the callback of zxv_bind in place when it knows the function.
        for kind, needed in [('zxv_bind', {'__c_value_callback'}),
                             ('zxv_bind_method', {'__c_bind_method', '<lambda>'}),
                             ('zx_bind', {'__c_value_partial', '__c_value_forward'})]:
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
            assert callbacks == needed, (kind, callbacks)
            print(f'PASS {kind}: only {" and ".join(sorted(needed))}')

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
