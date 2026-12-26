"""Compile a real PDF import to ZX and exercise the public reader and service."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

from run import ROOT, document

CLIENT = '''import { print } from "ziran";
import { readPage } from "ziran/pdf/pdf";
import source from "./fixture.pdf";
const page = readPage(source, 0, 120);
const next = readPage(source, 1, 120);
print(JSON.stringify([source.mime, page, next, readPage(source, 2, 120)]));
'''


def main():
    compiler = ROOT / 'build/ziran-compile'
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), MAKEFLAGS='-j1')
    with tempfile.TemporaryDirectory() as directory:
        tmp = Path(directory)
        (tmp / 'fixture.pdf').write_bytes(document('BT /F1 16 Tf 8 40 Td (First) Tj ET'))
        entry, image = tmp / 'main.ts', tmp / 'main.zx'
        entry.write_text(CLIENT)
        subprocess.run([compiler, 'source', entry, '-o', image], cwd=ROOT, env=env, check=True)
        output = subprocess.check_output([compiler, 'run', image], cwd=ROOT, env=env, text=True)
        mime, first, second, invalid = json.loads(output)
        assert mime == 'application/pdf' and invalid is None, output
        for page, width, height, text in [(first, 120, 80, 'First'), (second, 40, 60, 'Two')]:
            assert page['count'] == 2 and page['width'] == width and page['height'] == height, output
            assert page['text'] == text and page['image']['mime'] == 'image/png', output
        assert first['image']['__ziranImage'] != second['image']['__ziranImage'], output
        print('ZX PDF import, page dimensions, text, image replacement and out-of-range rejection passed')


if __name__ == '__main__':
    main()
