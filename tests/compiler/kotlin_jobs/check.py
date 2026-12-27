"""Compare structured launch, cancellation and completion order against Kotlin/JVM."""
from pathlib import Path
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from kotlin_package import check
from kotlin_sleep import run_jvm

for name in ('Jobs', 'Timers', 'Deferred', 'Scope', 'Receivers', 'Tracking', 'Structured'):
    source = HERE / f'{name}.kt'
    with tempfile.TemporaryDirectory() as tmp, tempfile.TemporaryFile() as output:
        run_jvm(source, Path(tmp), output, coroutines=True)
        output.seek(0)
        expected = output.read().decode()
        check([source], expected=expected)
