#!/usr/bin/env python3
"""Top-level await in JavaScript and TypeScript: interpreted, native, on the web and before a view.

The order of the lines is Node's. The view part needs Xvfb."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER, RUNNER = str(ROOT / 'build/ziran-compile'), str(ROOT / 'build/ziran-run')
ENV = {**os.environ, 'ZIRAN_ROOT': str(ROOT)}
# EXT is the extension. JavaScript leaves the types out.
FILES = {
    'wait': '''console.log("wait starts");
export const value = await new Promise<number>(r => setTimeout(() => r(3), 10));
console.log("wait ends");
export default function twice() { return value * 2; }
''',
    'plain': 'console.log("plain");\nexport let n = 1;\n',
    'uses': '''import { value } from "./wait.EXT";
import { n } from "./plain.EXT";
console.log("uses", value, n);
export const sum = value + n;
''',
    'main': '''import { sum } from "./uses.EXT";
import twice, { value } from "./wait.EXT";
console.log("main", sum, twice(), value);
for await (const v of [Promise.resolve(1), 2]) console.log(v);
try {
  await new Promise<void>((_, no) => setTimeout(() => no(new Error("late")), 1));
} catch (e) { console.log((e as Error).message); }
const { sum: again } = await import("./uses.EXT");
console.log(again);
''',
}
EXPECTED = 'wait starts\nplain\nwait ends\nuses 3 1\nmain 4 6 3\n1\n2\nlate\n4\n'
VIEW = '''const code = await new Promise<number>(r => setTimeout(() => r(7), 5));
function App() {
  return <window title="Late" width={200} height={100}>
    <main onFrame={() => { console.log("view", code); return { scrollY: 1 }; }}><p>Text</p></main>
  </window>;
}
export default App;
'''


def run(*command, **options):
    return subprocess.run([str(c) for c in command], cwd=ROOT, env=ENV, text=True,
                          capture_output=True, timeout=300, **options)


def build(source, output, *options):
    built = run(COMPILER, 'build', source, *options, '-o', output)
    assert built.returncode == 0, (source.name, options, built.stderr[-1500:])


def program(work, text, name):
    source = work / name
    source.write_text(text)
    build(source, source.with_suffix('.zx'))
    return run(RUNNER, source.with_suffix('.zx'))


def check_c_dependency(work):
    # The C initializer owns its static storage. It has no script evaluator.
    (work / 'counter.c').write_text('''#include <zx.h>
static int count = 40;
static zx_value next(zx_value unused) { return zxv_json_stringify(zxv_number(++count)); }
static void zx_module_init(void) { zxv_export("next", zxv_callback(next)); }
''')
    (work / 'bridge.ts').write_text('import { next } from "./counter.c";\n'
                                    'export function read() { return next(0); }\n')
    ran = program(work, 'import { read } from "./bridge";\n'
                        'console.log(read(), await Promise.resolve(read()));\n', 'counter.ts')
    assert ran.returncode == 0 and ran.stdout == '41 42\n', ran


def main():
    with tempfile.TemporaryDirectory(prefix='zx-await-') as folder:
        work = Path(folder).resolve()
        check_c_dependency(work)
        for ext in 'mjs', 'ts':
            for name, text in FILES.items():
                if ext == 'mjs':
                    text = text.replace('<number>', '').replace('<void>', '').replace(
                        '(e as Error)', 'e')
                (work / f'{name}.{ext}').write_text(text.replace('EXT', ext))
            build(work / f'main.{ext}', work / 'main.zx')
            ran = run(RUNNER, work / 'main.zx')
            assert ran.stdout == EXPECTED, (ext, ran.stdout, ran.stderr)
        build(work / 'main.ts', work / 'main', '--target', 'native')
        assert run(work / 'main').stdout == EXPECTED

        page = work / 'await'
        page.mkdir()
        build(work / 'main.ts', page / 'client', '--target', 'web')
        (page / 'client.html').rename(page / 'index.html')
        (page / 'client.html').write_text((page / 'index.html').read_text())
        (work / 'await.txt').write_text(EXPECTED)
        browser = run('node', ROOT / 'tests/zx-image/web_browser.mjs', work, 'await')
        assert browser.returncode == 0, browser.stderr[-1500:]

        ran = program(work, 'import { value } from "./wait.mjs";\nconsole.log("mixed", value);\n',
                      'mixed.ts')
        assert ran.stdout == 'wait starts\nwait ends\nmixed 3\n', ran
        ran = program(work, 'const x = await Promise.resolve(2);\n'
                            'export function main() { console.log("in main", x); }\n', 'entry.ts')
        assert ran.stdout == 'in main 2\n', ran
        ran = program(work, 'export {};\nawait Promise.reject(new Error("lost"));\n'
                            'console.log("never");\n', 'fails.ts')
        assert ran.returncode == 1 and 'Error: lost' in ran.stderr and not ran.stdout, ran
        # As in TypeScript, a file without an import or export is a script. JavaScript has no such rule.
        script = 'const x = await Promise.resolve(2);\nconsole.log(x);\n'
        (work / 'script.ts').write_text(script)
        built = run(COMPILER, 'build', work / 'script.ts', '-o', work / 'script.zx')
        assert built.returncode == 1 and 'TS1375' in built.stderr, built
        for name, text in (('module.ts', script + 'export {};\n'), ('script.mjs', script)):
            ran = program(work, text, name)
            assert ran.stdout == '2\n', ran
        (work / 'inner.ts').write_text('export {};\nfunction f() { await Promise.resolve(2); }\nf();\n')
        built = run(COMPILER, 'build', work / 'inner.ts', '-o', work / 'inner.zx')
        assert built.returncode == 1 and 'TS1308' in built.stderr, built

        (work / 'view.tsx').write_text(VIEW)
        build(work / 'view.tsx', work / 'view.zx')
        shown = run(ROOT / 'tools/private-display', RUNNER, work / 'view.zx')
        # The wrong answer to onFrame ends the program once the window is there.
        assert shown.stdout.startswith('view 7\n') and 'scrollY requires' in shown.stderr, shown
    print('top-level await PASS')


if __name__ == '__main__':
    main()
