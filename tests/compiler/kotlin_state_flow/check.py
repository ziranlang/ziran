"""Compare observable StateFlow behavior with kotlinx.coroutines on Kotlin/JVM."""
from pathlib import Path
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from kotlin_package import check
from kotlin_sleep import run_jvm

source = HERE / 'StateFlowProbe.kt'
with tempfile.TemporaryDirectory() as tmp, tempfile.TemporaryFile() as output:
    run_jvm(source, Path(tmp), output, coroutines=True)
    output.seek(0)
    expected = output.read().decode()
    check([source], expected=expected)
