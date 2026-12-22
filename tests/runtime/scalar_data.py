"""Check that a windowless program stores data however it is launched.

Run: python3 tests/runtime/scalar_data.py
"""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'tests/runtime/scalar-data.ts'


def check(name, command, directory):
    data = directory / name
    env = {**os.environ, 'XDG_DATA_HOME': str(data)}
    result = subprocess.run(command, cwd=ROOT, env=env, capture_output=True, text=True)
    lines = result.stdout.splitlines()
    assert result.returncode == 0 and lines[-1:] == ['stored'], (name, result)
    assert any(data.rglob('*')), f'{name} wrote outside its data directory'
    print(f'{name}: scalar data passed')


with tempfile.TemporaryDirectory(prefix='scalar-data-') as temporary:
    folder = Path(temporary)
    image = folder / 'scalar-data.zx'
    subprocess.run([ROOT / 'ziran', 'build', SOURCE, '--target', 'zx', '-o', image], cwd=ROOT,
                   check=True, stdout=subprocess.DEVNULL)
    package = folder / 'package'
    subprocess.run([ROOT / 'ziran', 'package', image, '-o', package], cwd=ROOT, check=True,
                   stdout=subprocess.DEVNULL)
    check('source', [ROOT / 'ziran', 'run', SOURCE], folder)
    check('image', [ROOT / 'build/ziran-run', image], folder)
    command = [package / 'ziran-run', '--config', package / 'launch.json']
    check('package', command, folder)
    (package / 'zx-data.so').unlink()
    result = subprocess.run(command, env={**os.environ, 'XDG_DATA_HOME': str(folder / 'none')},
                            capture_output=True, text=True)
    assert result.returncode and 'cannot load native provider data' in result.stderr, result
    print('package without its provider: named error passed')
    # A configuration that names its own data library must not need the standard one.
    (package / 'providers').mkdir(exist_ok=True)
    shutil.copy2(ROOT / 'build/zx-data.so', package / 'providers/data.so')
    launch = json.loads((package / 'launch.json').read_text())
    launch['libraries'] = [{'path': 'providers/data.so', 'name': 'data',
                            'entry': 'zx_data_prepare', 'stringService': False, 'ui': False}]
    (package / 'launch.json').write_text(json.dumps(launch))
    check('named-provider', command, folder)
