"""Compare structured launch, cancellation and completion order against Kotlin/JVM.

Name cases, such as Queue, to run only those.
"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from kotlin_package import check
from kotlin_sleep import run_jvm

CASES = ('Jobs', 'Timers', 'Deferred', 'Scope', 'Receivers', 'Tracking', 'Structured', 'Queue')


def compare(name):
    source = HERE / f'{name}.kt'
    with tempfile.TemporaryDirectory() as tmp, tempfile.TemporaryFile() as output:
        run_jvm(source, Path(tmp), output, coroutines=True)
        output.seek(0)
        check([source], expected=output.read().decode())


# Each case has its own directory. Four JVMs at 384 MB stay within the task budget.
with ThreadPoolExecutor(4) as pool:
    list(pool.map(compare, sys.argv[1:] or CASES))
