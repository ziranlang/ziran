"""Fetch only SDK-pinned ZX tools. Project manifests select names, never URLs."""

import hashlib
import json
import os
from pathlib import Path
import sys
import tempfile
import urllib.request

PINS = json.loads(Path(__file__).with_name('pins.json').read_text())


def verify(data, name, pin):
    if not data.startswith(b'ZX01') or hashlib.sha256(data).hexdigest() != pin['sha256']:
        raise ValueError(f'{name}: converter image failed verification')


def tool_image(name):
    pin = PINS[name]
    home = Path(os.environ.get('XDG_CACHE_HOME') or Path.home() / '.cache')
    cache = Path(os.environ.get('ZIRAN_CONVERTER_CACHE') or home / 'ziran' / 'converters')
    if not cache.is_absolute():
        raise ValueError('converter cache must be an absolute path')
    directory = cache / name / pin['commit']
    target = directory / f'{name}.zx'
    if target.exists():
        with target.open('rb') as file:
            verify(file.read(pin['bytes'] + 1), name, pin)
        return target

    url = f"https://git.waozi.xyz/ziran/{name}/raw/commit/{pin['commit']}/{target.name}"
    print(f"Fetching {name}.zx at {pin['commit'][:12]}", file=sys.stderr)
    request = urllib.request.Request(url, headers={'User-Agent': 'Ziran/1.0'})
    with urllib.request.urlopen(request, timeout=60) as response:
        data = response.read(pin['bytes'] + 1)
    verify(data, name, pin)
    # Never expose a partially written tool to another build.
    directory.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=directory) as stage:
        path = Path(stage) / target.name
        path.write_bytes(data)
        path.replace(target)
    return target
