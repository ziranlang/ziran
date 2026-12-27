"""Compare Sleep-style stream cleanup, type checks and loop control with Kotlin/JVM."""
import os
from pathlib import Path
import subprocess
import tempfile

from kotlin_sleep import ROOT, run_jvm


def main():
    source = Path(__file__).with_name('SleepControlFlow.kt')
    with tempfile.TemporaryDirectory() as tmp, tempfile.TemporaryFile() as output:
        scratch = Path(tmp)
        run_jvm(source, scratch, output)
        output.seek(0)
        expected = output.read()
        image = scratch / 'control.zx'
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
        subprocess.run([ROOT / 'build/ziran-compile', 'source', source, '-o', image],
                       cwd=ROOT, env=env, check=True, timeout=60)
        subprocess.run([ROOT / 'spec/zx-spec/build/zx01-check', image],
                       cwd=ROOT, check=True, timeout=60, stdout=subprocess.DEVNULL)
        actual = subprocess.check_output([ROOT / 'build/ziran-run', image],
                                         cwd=ROOT, env=env, timeout=60)
        if not expected or expected != actual:
            raise SystemExit(f'Sleep control flow mismatch\nJVM {expected!r}\nZX {actual!r}')
        print('ZX matched Kotlin/JVM for resource cleanup, overloads, sets and loop jumps')


if __name__ == '__main__':
    main()
