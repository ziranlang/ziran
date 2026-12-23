#!/usr/bin/env python3
"""A library learns when the program starts whether there is a page: one image for all places."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCES = ROOT / 'tests/compiler/page_places'
ENV = {**os.environ, 'ZIRAN_ROOT': str(ROOT)}
CONSOLE = 'console, undefined, undefined, ReferenceError window\n'
PAGE = 'page, object, function, heard, shown\n'
# Only the browser runner, which has the page's elements, contains this text.
RUNNER = 'a receiver function requires a function, a context'
# What each program prints in the console, as a native program and in Chromium, and
# whether it runs in the Wasm engine there. A native program has no document to use.
CASES = {'asks': ('no page\n', 'no page\n', 'page\n', True),
         'both': (CONSOLE, CONSOLE, PAGE, False),
         'uses': ('used true\n', None, 'used true\n', False)}

WORKER = """console.log = (...values) => postMessage(values.join(" "));
await import("./client.js");
"""
WORKER_PAGE = """<!doctype html><meta charset="utf-8"><title>Worker</title>
<script type="module">
  const worker = new Worker("worker.js", { type: "module" });
  worker.onmessage = (event) => console.log(event.data);
</script>
"""


def run(*command, **options):
    done = subprocess.run([str(c) for c in command], cwd=ROOT, env=ENV, text=True,
                          capture_output=True, timeout=300, **options)
    assert done.returncode == 0, (command, done.stdout[-500:], done.stderr[-1500:])
    return done.stdout


def compile(source, output, *options):
    run(ROOT / 'build/ziran-compile', 'build', source, *options, '-o', output)


def window(image):
    """What a window writes that a private display shows for a moment."""
    done = subprocess.run([str(c) for c in (ROOT / 'tools/private-app', 'timeout', 8, *image)],
                          cwd=ROOT, env=ENV, text=True, capture_output=True, timeout=120)
    return next((line + '\n' for line in done.stderr.splitlines()
                 if line.startswith(("console, ", "page, "))), done)


def main():
    with tempfile.TemporaryDirectory(prefix='zx-places-') as folder:
        work = Path(folder).resolve()
        for name, (console, native, page, engine) in CASES.items():
            source = SOURCES / f'{name}.mjs'
            compile(source, work / 'a.zx')
            assert run(ROOT / 'build/ziran-run', work / 'a.zx') == console, name
            if native:
                compile(source, work / 'a', '--target', 'native')
                assert run(work / 'a') == native, name
            site = work / name
            site.mkdir()
            compile(source, site / 'client', '--target', 'web')
            assert (RUNNER not in (site / 'client.js').read_text()) == engine, name
            shutil.copy(site / 'client.html', site / 'index.html')
            (work / f'{name}.txt').write_text(page)
            run('node', ROOT / 'tests/zx-image/web_browser.mjs', work, name)
        # The same program as the script of a worker, which has no page.
        site = work / 'worker'
        site.mkdir()
        compile(SOURCES / 'asks.mjs', site / 'client', '--target', 'web')
        (site / 'worker.js').write_text(WORKER)
        (site / 'client.html').write_text(WORKER_PAGE)
        (work / 'worker.txt').write_text('no page\n')
        run('node', ROOT / 'tests/zx-image/web_browser.mjs', work, 'worker')
    # A private display sees this checkout, but no other temporary folder.
    with tempfile.TemporaryDirectory(prefix='page-places-', dir=ROOT / 'build') as folder:
        work = Path(folder)
        compile(SOURCES / 'window.tsx', work / 'a.zx')
        assert window((ROOT / 'build/ziran-run', work / 'a.zx')) == PAGE
        # A native window has no HTML document yet, so libraries must not look for one.
        compile(SOURCES / 'window.tsx', work / 'a', '--target', 'native')
        assert window((work / 'a',)) == CONSOLE
    print('PASS the page is found where there is one')


if __name__ == '__main__':
    main()
