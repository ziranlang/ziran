"""Close a moving GPU view and check that its render thread draws no more of it.

Run python3 tests/ui/gpu_view_close.py from the SDK checkout. It needs no display.
"""
from pathlib import Path
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
packages = ['freetype2', 'xft', 'pangocairo', 'cairo-xlib', 'egl']
flags = shlex.split(subprocess.run(['pkg-config', '--cflags', *packages], check=True,
                                   capture_output=True, text=True).stdout)
with tempfile.TemporaryDirectory(prefix='ziran-gpu-view-close-') as directory:
    binary = Path(directory) / 'gpu-view-close'
    subprocess.run(['cc', '-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-fsanitize=address',
                    '-Isrc', *flags, '-Wl,--wrap=zx_executor_destroy', 'src/platform/x11/gpu_view.c',
                    'src/runtime/threading.c', 'tests/ui/gpu_view_close.c', '-pthread', '-o', str(binary)],
                   cwd=root, check=True)
    subprocess.run([str(binary)], cwd=root, check=True, timeout=30)
