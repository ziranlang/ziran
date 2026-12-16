#!/usr/bin/env python3
"""Focused real ZX consumers and private installed source-zero provider."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent


def run(*args, cwd=ROOT, env=None):
    subprocess.run([str(a) for a in args], cwd=cwd, env=env, check=True)


run(ROOT / 'ziran', 'update', cwd=HERE)
run(ROOT / 'ziran', 'update', cwd=HERE / 'provider')
run(ROOT / 'ziran', 'run', HERE / 'protocol.ts')
run(ROOT / 'ziran', 'run', HERE / 'utf8.lua')
with tempfile.TemporaryDirectory(prefix='ziran-app-links-') as scratch:
    env = os.environ.copy()
    env['ZIRAN_APPS_ROOT'] = str(Path(scratch) / 'apps')
    image = Path(scratch) / 'notes.zx'
    run(ROOT / 'ziran', 'build', HERE / 'provider/provider.ts', '--target', 'zx', '-o', image)
    run(ROOT / 'tools/install-app', HERE / 'provider', image, env=env)
    run(ROOT / 'ziran', 'run', HERE / 'installed.ts', env=env)
