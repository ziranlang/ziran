"""Compare structured launch, cancellation and completion order against Kotlin/JVM.

Name cases, such as Queue, to run only those.
"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from kotlin_package import ENV, ROOT, check
from kotlin_sleep import run_jvm

CASES = ('Jobs', 'Timers', 'Deferred', 'Scope', 'Receivers', 'Tracking', 'Structured', 'Queue', 'Blocking')


def compare(name):
    source = HERE / f'{name}.kt'
    with tempfile.TemporaryDirectory() as tmp, tempfile.TemporaryFile() as output:
        run_jvm(source, Path(tmp), output, coroutines=True)
        output.seek(0)
        expected = output.read().decode()
        if name == 'Blocking':
            # The blocking event loop needs the native process.sleep service.
            result = subprocess.run([ROOT / 'build/ziran-compile', 'run', source], cwd=ROOT, env=ENV,
                                    capture_output=True, text=True, timeout=60)
            assert result.returncode == 0 and result.stdout == expected, result
            print(f'PASS {source.name}')
        else:
            check([source], expected=expected)


# Each case has its own directory. Four JVMs at 384 MB stay within the task budget.
with ThreadPoolExecutor(4) as pool:
    list(pool.map(compare, sys.argv[1:] or CASES))

if not sys.argv[1:]:
    run = subprocess.run([ROOT / 'build/ziran-compile', 'run', HERE / 'Uncaught.kt'], cwd=ROOT, env=ENV,
                         capture_output=True, text=True, timeout=60)
    assert (run.returncode, run.stdout) == (1, '7\ncaught inner\nstart\n') and \
        'IllegalStateException: loud' in run.stderr, run
    print('PASS Uncaught.kt')
