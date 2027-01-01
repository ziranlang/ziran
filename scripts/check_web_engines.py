#!/usr/bin/env python3
"""Refuse a release whose finished web engines are outdated or not all published.

usage: check_web_engines.py [--modules]

tools/web/engines.json records every source of the engines. All of them have to be
the ones in this checkout, and the registry has to hold every engine as recorded.
--modules prints the repositories that hold such sources, for a checkout without them."""
import gzip
import hashlib
import json
import os
import re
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

VARIANTS = {host + mode + patterns for host in ('console', 'view')
            for mode in ('', '-async') for patterns in ('', '-patterns')}
FILES = {'native-module.mjs', 'native-module.wasm'}
REQUIRED = {'tools/web/engines.ts', 'tools/web/natives.ts', 'tools/web/host-cache.ts',
            'tools/web/parts.ts', 'tools/web/zoneinfo.ts', 'src/platform/web/native.c'}


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def fingerprint(parts):
    # Match JSON.stringify, including the insertion order of both maps.
    return sha256(json.dumps(parts, separators=(',', ':'), ensure_ascii=False).encode('utf-8'))


def check_digest(label, value):
    if not isinstance(value, str) or not re.fullmatch('[0-9a-f]{64}', value):
        raise ValueError(f'invalid SHA-256 digest for {label}')


def source_order(path):
    # JavaScript Array.sort compares UTF-16 code units.
    return path.encode('utf-16-be')


def validate(record):
    """Check the dependency record before reading sources or fetching packages."""
    if not isinstance(record, dict):
        raise ValueError('expected an object')
    if 'format' not in record and 'variants' not in record:
        return  # Legacy engines share one source list and package folder.
    if record.get('format') != 2:
        raise ValueError('expected format 2')
    if not isinstance(record.get('emcc'), str) or not record['emcc']:
        raise ValueError('expected an emcc version string')
    for key in ('variants', 'engines'):
        if not isinstance(record.get(key), dict) or record[key].keys() != VARIANTS:
            raise ValueError(f'{key} must list exactly the eight web engines')

    sources = record.get('sources')
    if not isinstance(sources, dict) or list(sources) != sorted(sources, key=source_order):
        raise ValueError('expected a sorted sources map')
    for path, digest in sources.items():
        if ('\\' in path or '\x00' in path
                or any(part in ('', '.', '..') for part in path.split('/'))):
            raise ValueError(f'invalid source path: {path!r}')
        check_digest(path, digest)

    used = set()
    for name, files in record['engines'].items():
        if not isinstance(files, dict) or files.keys() != FILES:
            raise ValueError(f'{name} must contain native-module.mjs and native-module.wasm')
        for file, digest in files.items():
            check_digest(f'{name}/{file}', digest)
        variant = record['variants'][name]
        if not isinstance(variant, dict):
            raise ValueError(f'invalid variant: {name}')
        inputs = variant.get('inputs')
        if (not isinstance(inputs, list) or not all(isinstance(path, str) for path in inputs)
                or inputs != sorted(set(inputs), key=source_order)):
            raise ValueError(f'{name} inputs must be sorted and unique')
        if missing := REQUIRED.difference(inputs):
            raise ValueError(f'{name} is missing required inputs: {sorted(missing)}')
        if unknown := set(inputs).difference(sources):
            raise ValueError(f'{name} inputs missing from sources: {sorted(unknown)}')
        used.update(inputs)
        for key in ('tool', 'fingerprint'):
            check_digest(f'{name} {key}', variant.get(key))
        selected = {path: sources[path] for path in inputs}
        expected = fingerprint([2, record['emcc'], name, variant['tool'], selected, files])
        if variant['fingerprint'] != expected:
            raise ValueError(f'{name} fingerprint does not match its dependencies and files')
    if used != sources.keys():
        raise ValueError(f'sources unused by any variant: {sorted(sources.keys() - used)}')


def modules(record):
    """The repositories with sources of the engines."""
    listed = subprocess.check_output(
        ['git', 'config', '-f', ROOT / '.gitmodules', '--get-regexp', r'\.path$'], text=True)
    paths = [line.split(' ', 1)[1] for line in listed.splitlines()]
    lock = ROOT / 'modules/versions.json'
    if lock.is_file():
        paths.extend('modules/' + name for name in json.loads(lock.read_text()))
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
    shared = None
    if 'format' not in record:
        shared = fingerprint([record['emcc'], record['sources']])
    for name, files in record['engines'].items():
        version = shared or record['variants'][name]['fingerprint']
        folder = f'{REGISTRY}/api/packages/ziran/generic/web-engine/{version}'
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
    try:
        record = json.loads(file.read_text(encoding='utf-8'))
        validate(record)
    except ValueError as error:
        raise SystemExit(f'Invalid {RECORD}: {error}') from None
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
