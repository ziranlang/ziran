#!/usr/bin/env python3
"""Refuse a release whose finished web engines are outdated or not all published.

usage: check_web_engines.py [--modules]

tools/web/engines.json records every source of the engines. All of them have to be
the ones in this checkout, and the registry has to hold every engine as recorded.
--modules prints the submodules that hold such sources, for a checkout without them."""
import gzip
import hashlib
import json
import os
import subprocess
import sys
from http.client import HTTPException
from pathlib import Path
from urllib.request import Request, urlopen

ROOT = Path(os.environ.get('ZIRAN_ROOT', Path(__file__).resolve().parents[1]))
RECORD = 'tools/web/engines.json'
REGISTRY = os.environ.get('ZIRAN_REGISTRY', 'https://git.waozi.xyz').rstrip('/')
# The registry refuses clients it does not know as browsers.
AGENT = ('Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) '
         'Chrome/131.0 Safari/537.36')


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def modules(record):
    """The submodules with sources of the engines."""
    listed = subprocess.check_output(
        ['git', 'config', '-f', ROOT / '.gitmodules', '--get-regexp', r'\.path$'], text=True)
    paths = [line.split(' ', 1)[1] for line in listed.splitlines()]
    return [path for path in paths
            if any(source.startswith(path + '/') for source in record['sources'])]


def outdated(record):
    """The recorded sources that are different or missing here."""
    for name, digest in record['sources'].items():
        file = ROOT / name
        if not file.is_file():
            yield f'{name} is missing'
        elif sha256(file.read_bytes().replace(b'\r\n', b'\n')) != digest:
            yield f'{name} has changed'


def unpublished(record):
    """What is wrong with the published files. engines.ts makes the same addresses."""
    parts = json.dumps([record['emcc'], record['sources']], separators=(',', ':'),
                       ensure_ascii=False)
    folder = f'{REGISTRY}/api/packages/ziran/generic/web-engine/{sha256(parts.encode())}'
    for name, files in record['engines'].items():
        for file, digest in files.items():
            url = f'{folder}/{name}{Path(file).suffix}.gz'
            try:
                with urlopen(Request(url, headers={'User-Agent': AGENT}), timeout=60) as answer:
                    data = gzip.decompress(answer.read())
            except (EOFError, HTTPException, OSError) as error:
                yield f'{url}: {error}'
                continue
            if sha256(data) != digest:
                yield f'{url} is not the recorded file'
            elif file.endswith('.wasm') and b'zx-addresses' not in data:
                yield f'{url} cannot be cut to a program'


def main():
    file = ROOT / RECORD
    if not file.exists():
        raise SystemExit(f'{RECORD} is missing: build and publish the web engines first')
    record = json.loads(file.read_text(encoding='utf-8'))
    if sys.argv[1:] == ['--modules']:
        print(*modules(record))
        return
    if faults := list(outdated(record)):
        raise SystemExit('The finished web engines are older than their sources:\n  '
                         + '\n  '.join(faults[:20])
                         + f'\n{len(faults)} in all. See docs/distribution.md.')
    if faults := list(unpublished(record)):
        raise SystemExit('The finished web engines are not all published:\n  '
                         + '\n  '.join(faults))
    print(f"PASS {len(record['engines'])} web engines are current and published")


if __name__ == '__main__':
    main()
