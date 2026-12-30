"""Update one SDK converter pin from a verified, pushed module checkout."""

import argparse
import hashlib
import json
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('checkout', type=Path)
args = parser.parse_args()
repo = args.checkout.resolve()
name = repo.name
if name not in ('zx2asm', 'zx2native', 'zx2exe', 'zx2wasm', 'zx2apk'):
    parser.error('expected a Ziran converter checkout')


def git(*words):
    return subprocess.check_output(['git', '-C', repo, *words])


commit = git('rev-parse', 'HEAD').decode().strip()
remote = f'https://git.waozi.xyz/ziran/{name}.git'
head = git('ls-remote', remote, 'refs/heads/master').decode().split()
if not head or head[0] != commit:
    parser.error('push the verified converter to master before pinning it')
image = git('show', f'{commit}:{name}.zx')
if not image.startswith(b'ZX01'):
    parser.error('expected a ZX01 image')
path = Path(__file__).with_name('pins.json')
pins = json.loads(path.read_text())
pins[name] = dict(commit=commit, sha256=hashlib.sha256(image).hexdigest(), bytes=len(image))
path.write_text(json.dumps(pins, indent=2, sort_keys=True) + '\n')
