#!/usr/bin/env python3
"""JSX compiles in a package folder that has a package manifest but no ziran.toml."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]

with tempfile.TemporaryDirectory(prefix='ziran-jsx-package-') as directory:
    folder = Path(directory)
    (folder / 'zx-package.json').write_text(json.dumps({
        'format': 1, 'name': 'test/view', 'dependencies': {},
        'entries': {'view': {'source': 'view.tsx', 'kind': 'library'}}}))
    (folder / 'view.tsx').write_text(
        'export function View() {\n  return <p>Text</p>;\n}\n')
    for command in (['check', 'view.tsx'], ['build', 'view.tsx', '-o', 'view.zx']):
        result = subprocess.run([ROOT / 'build/ziran-compile', *command], cwd=folder,
                                env=dict(os.environ, ZIRAN_ROOT=str(ROOT)),
                                capture_output=True, text=True)
        assert result.returncode == 0, result.stderr
print('PASS JSX in a package without ziran.toml')
