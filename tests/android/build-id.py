#!/usr/bin/env python3
"""The same library linked with other debug data must keep its build ID."""
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
NOTE = bytes.fromhex('040000001400000003000000') + b'GNU\0'


def main():
    with tempfile.TemporaryDirectory() as temporary:
        results = []
        for code, linked in ((b'code', b'a' * 20), (b'code', b'b' * 20), (b'edit', b'a' * 20)):
            library, symbols = Path(temporary, 'library'), Path(temporary, 'symbols')
            library.write_bytes(b'head' + NOTE + linked + code)
            symbols.write_bytes(b'debug' + NOTE + linked + b'paths')
            subprocess.run([sys.executable, ROOT / 'android/build-id.py', library, symbols], check=True)
            named = library.read_bytes()
            identity = named[20:40]
            assert named == b'head' + NOTE + identity + code
            assert symbols.read_bytes() == b'debug' + NOTE + identity + b'paths'
            results.append(identity)
        assert results[0] == results[1] != results[2]
    print('PASS Android build IDs follow the shipped library')


if __name__ == '__main__':
    main()
