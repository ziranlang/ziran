#!/usr/bin/env python3
"""assetReady() reads a file beside the program; asset() then hands it over whole."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
COMPILER = Path(sys.argv[1] if len(sys.argv) > 1 else ROOT / 'build/ziran-compile').resolve()
PROGRAM = '''import { asset, assetReady, assetText } from "ziran/assets/assets";
const big = assetReady("assets/big.bin");
const at_once = asset("assets/note.txt")?.mime;
assetReady("assets/none.bin");
while (!assetReady("assets/big.bin") || !assetReady("assets/none.bin")) {}
assetReady("assets/waited.txt");
print(big, at_once, asset("assets/none.bin"), asset("assets/waited.txt")?.mime);
print(asset("assets/big.bin")?.mime, assetReady("assets/big.bin"));
print(assetText("assets/note.txt"), assetReady("../note.txt"));
assetReady("assets/unused.bin");
'''
EXPECTED = '''false text/plain undefined text/plain
application/octet-stream true
note true
'''

links, waiting = {}, ['ziran/assets']
while waiting:
    name = waiting.pop()
    if name not in links:
        links[name] = ROOT / 'modules' / name.removeprefix('ziran/')
        package = json.loads((links[name] / 'zx-package.json').read_text())
        waiting += package.get('dependencies', {})
with tempfile.TemporaryDirectory(prefix='asset-ready-') as temporary:
    app = Path(temporary)
    (app / 'assets').mkdir()
    for name in ('big.bin', 'unused.bin'):
        (app / 'assets' / name).write_bytes(os.urandom(1 << 20) * 16)
    for name in ('note.txt', 'waited.txt'):
        (app / 'assets' / name).write_text('note')
    (app / 'main.ts').write_text(PROGRAM)
    (app / 'ziran.toml').write_text(
        '[app]\nsource = "main.ts"\n[dependencies]\n"ziran/assets" = "latest"\n')
    (app / 'ziran.local.toml').write_text(
        '[links]\n' + ''.join(f'"{n}" = "{p}"\n' for n, p in links.items()))
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
    for command in (['update'], ['build', 'main.ts', '--target', 'native', '-o', 'app']):
        subprocess.run([COMPILER, *command], cwd=app, env=env, check=True,
                       stdout=subprocess.DEVNULL)
    result = subprocess.run([app / 'app'], cwd=app, capture_output=True, text=True,
                            timeout=20)
    assert (result.returncode, result.stdout) == (0, EXPECTED), result
print('asset ready: ok')
