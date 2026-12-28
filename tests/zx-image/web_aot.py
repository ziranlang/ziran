#!/usr/bin/env python3
"""Check a fixed web image with all its application functions linked into Wasm."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / os.environ.get('BUILD_DIR', 'build')


def main():
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_WEB_AOT='1')
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        output = root / 'aot' / 'client'
        source = root / 'app.lua'
        source.write_text('''local function counter(start)
  return function(delta) start = start + delta; return start end
end
local next = counter(1)
for i = 1, 2000 do next(i) end
print(next(2))
''')
        command = [BUILD / 'ziran-compile', 'build', source, '--target', 'web', '-o', output]
        subprocess.run(command, env=env, check=True)
        assert 'integrity' in output.with_suffix('.js').read_text()
        assert 'zxLiveCode' not in (output.parent / 'client-native-module.mjs').read_text()
        assert not list(output.parent.glob('*.ll'))
        (root / 'aot.txt').write_text('2001003\n')
        subprocess.run(['node', Path(__file__).with_name('web_browser.mjs'), root, 'aot'], check=True)
        for option in ['ZIRAN_WEB_RUNNER', 'ZIRAN_WEB_PREVIEW', 'ZIRAN_NATIVE_PROFILE']:
            failed = subprocess.run(command, env={**env, option: '1'}, capture_output=True, text=True)
            assert failed.returncode and 'ZIRAN_WEB_AOT' in failed.stderr, failed.stderr


if __name__ == '__main__':
    main()
