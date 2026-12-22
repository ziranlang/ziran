#!/usr/bin/env python3
"""Run awaitables, promises and disposable stacks on every engine.

Node gives the text for promises and Array.fromAsync; Node 22 has no disposable stacks.
"""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
EXPECTED = """\
main waits true
body result finished
broken failed its own error
first new value
1 0
value arrived
last failed refused
job one, first done new value, second failed new error
"""
STACKS = """\
body a b null
dispose b
dispose a
dispose e2
dispose e1
SuppressedError e1 SuppressedError e2 body
5 undefined false
true false true
defer
adopt 5
dispose u
true
ReferenceError
TypeError
TypeError
TypeError
TypeError
hi true false [object DisposableStack]
DisposableStack 0 true true
async body
dispose C
dispose B
async start A
async end A
after
dispose E2
async start E1
async end E1
SuppressedError E1 E2 body
defer
true true
adopt 1
async start T
async end T
undefined undefined
loop L1
async start L1
async end L1
loop L2
async start L2
async end L2
TypeError
"""
TYPED_STACKS = """\
5 true false
adopt 5
deferred
true true
late
true true
[ 1, 2 ]
7
"""


def run(*command, env):
    result = subprocess.run(list(map(str, command)), cwd=ROOT, env=env,
                            text=True, capture_output=True, timeout=300)
    if result.returncode:
        lines = (result.stdout + result.stderr).splitlines()
        raise RuntimeError("\n".join(line[:300] for line in lines[-40:]))
    return result.stdout


def main():
    build = Path(os.environ.get("BUILD_DIR", ROOT / "build"))
    compiler = build / "ziran-compile"
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), TMPDIR=str(work), ZIRAN_BUILD_JOBS="1")
        tests = ROOT / "tests/zx-image"
        promises, arrays = tests / "promises.js", tests / "array-from-async.js"
        for label, source, expected in (
                ("awaitables and jobs", tests / "awaitables.ts", EXPECTED),
                ("promises", promises, run("node", promises, env=env)),
                ("Array.fromAsync", arrays, run("node", arrays, env=env)),
                ("disposable stacks", tests / "disposables.js", STACKS),
                ("typed disposable stacks", tests / "disposables.ts", TYPED_STACKS)):
            image, native = work / (source.stem + ".zx"), work / source.stem
            run(compiler, "build", source, "-o", image, env=env)
            run(compiler, "build", source, "--target", "native", "-o", native, env=env)
            for name, command in (("core", [build / "zx-core", image]),
                                  ("full", [build / "ziran-run", image]), ("native", [native])):
                actual = run(*command, env=env)
                if actual != expected:
                    raise AssertionError(f"{label}, {name}\n{expected}\n{actual}")
                print(f"PASS {name}: {label}")


if __name__ == "__main__":
    main()
