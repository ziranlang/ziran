#!/usr/bin/env python3
"""A project without the DOM library keeps the host timers of types/ziran-core.d.ts
and still has no page.

    python3 tests/compiler/library_timers.py
"""
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

TIMERS = '''const each = setInterval(() => { clearInterval(each); print("tick"); }, 1);
clearTimeout(setTimeout(() => print("cleared"), 1));
const frame: number = requestAnimationFrame((time: number) => {});
cancelAnimationFrame(frame);
setTimeout(() => print("later"), 60);
queueMicrotask(() => print("micro"));
'''


def ziran(*arguments):
    return subprocess.run([ROOT / 'ziran', *arguments], capture_output=True, text=True)


with tempfile.TemporaryDirectory() as directory:
    folder = Path(directory)
    (folder / 'tsconfig.json').write_text('{"compilerOptions": {"lib": ["ES2022"], "strict": true}}')
    timers, page = folder / 'timers.ts', folder / 'page.ts'
    timers.write_text(TIMERS)
    page.write_text('print(document.title);\n')

    run = ziran('run', timers)
    assert run.returncode == 0 and run.stdout == 'micro\ntick\nlater\n', run
    check = ziran('check', page)
    assert check.returncode and "cannot find name 'document'" in check.stdout + check.stderr, check
print('host timers without the DOM library: ok')
