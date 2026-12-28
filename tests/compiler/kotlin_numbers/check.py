"""Compare whole-number and Char arithmetic with Kotlin/JVM and check typed intent extras."""
from pathlib import Path
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from kotlin_package import check
from kotlin_sleep import run_jvm

for name in ('NumberTypes.kt', 'DateParts.kt', 'CharArithmetic.kt'):
    source = HERE / name
    with tempfile.TemporaryDirectory() as tmp, tempfile.TemporaryFile() as output:
        run_jvm(source, Path(tmp), output)
        output.seek(0)
        check([source], expected=output.read().decode())
check([HERE / 'IntentExtras.kt'], expected='9000000000000\n9000000000000\n0\n')
