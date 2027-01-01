#!/usr/bin/env python3
"""Functions of numbers call native functions and function values from machine code
without values. The program gives the same output interpreted, compiled and from a
native compiler, and a call of no function names the same lines."""
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "tests/compiler/host_calls.c"
COMPILER, RUNNER = ROOT / "build/ziran-compile", ROOT / "build/ziran-run"


def run(*command, status=0):
    done = subprocess.run(list(map(str, command)), cwd=ROOT, capture_output=True,
                          text=True, timeout=300,
                          env={**os.environ, "ZIRAN_ROOT": str(ROOT)})
    assert done.returncode == status, (command, done.returncode, done.stdout, done.stderr)
    return done


def main():
    with tempfile.TemporaryDirectory(prefix="host-calls-") as directory:
        work = Path(directory)
        image, native = work / "calls.zx", work / "native"
        run(COMPILER, "encode", SOURCE, "-o", image)
        run(os.environ.get("CC", "cc"), "-w", "-O1", SOURCE, "-o", native)
        run(COMPILER, "emit-native", image, "-o", work / "calls.ll")
        code = (work / "calls.ll").read_text()
        asks = [int(n) for n in re.findall(r"@zx_ir_typed_call\(ptr %mem, i32 (\d+)", code)
                if int(n) >> 31]
        natives = sum(n >> 2 & 1 for n in asks)
        assert natives >= 1 and len(asks) - natives >= 10, asks
        expected = run(native).stdout
        ways = {"interpreted": [RUNNER, image]}
        # Without --no-gpu, a computer with a usable GPU writes the machine code there.
        for name, options in (("compiled", ["--no-gpu"]), ("packaged", [])):
            app = work / name
            run(COMPILER, "package", image, "-o", app, *options)
            ways[name] = [app / "ziran-run", "--config", app / "launch.json", image]
        for name, command in ways.items():
            assert run(*command).stdout == expected, name
            failure = run(*command, "none", status=1)
            named = re.findall(r"host_calls\.c:\d+: in \w+", failure.stderr)
            assert failure.stdout == expected and "not callable" in failure.stderr, failure
            assert named[0] == f"host_calls.c:{line('t->event(n, text);')}: in send", failure
            print(f"PASS host calls {name}: the native output, and a call of no function "
                  "names its line")


def line(text):
    return 1 + SOURCE.read_text()[:SOURCE.read_text().index(text)].count("\n")


if __name__ == "__main__":
    main()
