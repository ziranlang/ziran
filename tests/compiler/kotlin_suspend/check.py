"""Run python3 -B tests/compiler/kotlin_suspend/check.py [--jvm-only] from the SDK."""

import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from kotlin_sleep import ROOT, run_jvm


PREFIX = b"""suspended
back after start
first 7
suspended
back after first
"""
EXPECTED = (b"24\n" + PREFIX + b"""second 3
returned 4
cleanup
released
completed 8
back after second
""" + PREFIX + b"""caught invalid destination
cleanup
released
failed invalid destination
back after second
""")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--jvm-only", action="store_true")
    args = parser.parse_args()
    source = HERE / "Suspend.kt"
    with tempfile.TemporaryDirectory() as tmp:
        scratch = Path(tmp)
        with tempfile.TemporaryFile() as output:
            run_jvm(source, scratch, output)
            output.seek(0)
            reference = output.read()
        if reference != EXPECTED:
            raise SystemExit(f"Unexpected JVM suspension trace: {reference!r}")
        print("Kotlin/JVM passed nested suspension, return and failure ordering", flush=True)
        if args.jvm_only:
            return

        image = scratch / "Suspend.zx"
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
        subprocess.run([ROOT / "build/ziran-compile", "source", source, "-o", image],
                       cwd=ROOT, env=env, timeout=60, check=True)
        actual = subprocess.check_output([ROOT / "build/ziran-run", image],
                                         cwd=ROOT, env=env, timeout=60)
        if actual != reference:
            raise SystemExit(f"Suspension trace mismatch\nJVM {reference!r}\nZX  {actual!r}")
        print("ZX matched Kotlin/JVM")


if __name__ == "__main__":
    main()
