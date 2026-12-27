"""Run the Material3 theme fixture with the SDK compiler and ZX runner."""
import os
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]


def run(tool, *args, error=None):
    result = subprocess.run([ROOT / 'build' / tool, *args], cwd=ROOT, text=True,
                            env=dict(os.environ, ZIRAN_ROOT=str(ROOT)),
                            capture_output=True, timeout=60)
    if error is None:
        if result.returncode:
            raise ValueError(result.stderr + result.stdout)
    elif result.returncode != 1 or error not in result.stderr:
        raise ValueError((args, result.returncode, result.stderr))
    return result.stdout


with tempfile.TemporaryDirectory() as directory:
    image = Path(directory) / 'theme.zx'
    run('ziran-compile', 'source', HERE / 'run.ts', '-o', image)
    output = run('ziran-run', image)
    if output != 'Kotlin theme passed\n':
        raise ValueError(output)
    invalid = Path(directory) / 'Invalid.kt'
    header = ('import androidx.compose.material3.*\nimport androidx.compose.ui.graphics.*\n'
              'import androidx.compose.ui.text.font.*\nimport androidx.compose.ui.unit.*\n')
    for call in ('darkColorScheme(surfaceDim = Color(0xff000000), surfaceDim = Color(0xffffffff))',
                 'Shapes(unknown = 1.dp)', 'Typography().bodyLarge.copy(fontSze = 12.sp)'):
        invalid.write_text(header + 'fun invalid() = ' + call + '\n')
        run('ziran-compile', 'check', invalid, error='unexpected or duplicate Material theme argument')
    invalid.write_text(header + 'fun invalid() = FontWeight.Heavy\n')
    run('ziran-compile', 'check', invalid, error='unknown FontWeight')
print('Kotlin theme passed, including four diagnostics')
