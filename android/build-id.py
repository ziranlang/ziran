"""Name a stripped library after its own content, not after its debug data.

The linker hashes symbols and debug paths too, so the same code built in two
folders got two names. Usage: build-id.py STRIPPED SYMBOLS
"""
import hashlib
from pathlib import Path
import sys

NOTE = bytes.fromhex('040000001400000003000000') + b'GNU\0'
SIZE = 20


def identity(path):
    data = path.read_bytes()
    if data.count(NOTE) != 1:
        raise SystemExit(f'{path}: expected one SHA-1 build ID')
    start = data.index(NOTE) + len(NOTE)
    return data[:start], data[start:start + SIZE], data[start + SIZE:]


def main():
    stripped, symbols = map(Path, sys.argv[1:])
    before, old, after = identity(stripped)
    head, copied, tail = identity(symbols)
    if old != copied:
        raise SystemExit(f'{symbols}: build ID belongs to another library')
    new = hashlib.sha1(before + bytes(SIZE) + after).digest()
    stripped.write_bytes(before + new + after)
    symbols.write_bytes(head + new + tail)


if __name__ == '__main__':
    main()
