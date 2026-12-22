#!/usr/bin/env python3
"""--sdk-from on a checkout takes package imports from it, not from the
entry's own lock. Without the option a project keeps using its lock."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = os.environ.get('ZIRAN_COMPILE', str(ROOT / 'build/ziran-compile'))
SOURCES = {
    'main.tsx': 'import { Counter } from "ziran/counter/counter";\n'
                'export default (\n'
                '  <window title="Count" w={200} h={100}>\n'
                '    <Counter id="one" label="One" />\n'
                '  </window>\n'
                ');\n',
    'main.jsx': 'import { useState } from "ziran/react";\n'
                'export const state = useState;\n',
    'main.lua': 'local react = require("ziran/react")\n'
                'print(type(react.createElement))\n',
    'main.c': '#include <zx.h>\n'
              'Value make(void) { return zx_import("ziran/react", "createElement"); }\n',
}


def encode(source, image, *options):
    return subprocess.run([COMPILER, 'encode', source, *options, '-o', image],
                          cwd=ROOT, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)),
                          capture_output=True, text=True, timeout=60)


with tempfile.TemporaryDirectory(prefix='ziran-sdk-imports-') as directory:
    work = Path(directory)
    (work / 'ziran.toml').write_text('[dependencies]\n"ziran/three" = "latest"\n')
    (work / 'ziran.lock').write_text('{"format":3,"dependencies":{"ziran/three":"latest"},'
                                     '"packages":{},"imports":{}}\n')
    for name, text in SOURCES.items():
        source, image = work / name, work / (name + '.zx')
        source.write_text(text)
        locked = encode(source, image)
        assert locked.returncode and not image.exists(), (name, locked.stderr)
        checkout = encode(source, image, '--sdk-from', str(ROOT))
        assert not checkout.returncode and image.stat().st_size, (name, checkout.stderr)
print('PASS SDK imports: tsx, jsx, lua and c')
