"""Run the check of models that are read beside the program on a private display."""
import os
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[2]
env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(root))
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    env.pop(key, None)
with tempfile.TemporaryDirectory(prefix='ziran-model-ready-') as directory:
    app, output = Path(directory) / 'app', Path(directory) / 'output'
    subprocess.run([root / 'build/ziran-compile', 'build', 'tests/ui/model_ready.tsx',
                    '--target', 'native', '-o', app], cwd=root, env=env, check=True)
    env.update(HOME=directory, XDG_DATA_HOME=directory, XDG_CONFIG_HOME=directory,
               XDG_CACHE_HOME=directory, XDG_RUNTIME_DIR=directory)
    with open(output, 'wb') as file, subprocess.Popen(
            [root / 'tools/private-display', 'stdbuf', '-oL', app], env=env, stdout=file,
            stderr=subprocess.STDOUT) as window:
        try:
            window.wait(10)
        except subprocess.TimeoutExpired:
            window.terminate()
    text = output.read_text(errors='replace')
if 'read beside the program' not in text or 'PASS model ready' not in text:
    raise SystemExit('The model was not read beside the program:\n' + text[-2000:])
print('PASS model ready')
