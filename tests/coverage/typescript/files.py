"""List conformance inputs independently of diagnostic adapter eligibility."""
import json
from pathlib import Path
import re
import sys
from lxml import html
import tarfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'conformance'))
from corpus import SOURCES, fetch

pin = SOURCES['typescript']
url = f"https://codeload.github.com/{pin['repo']}/tar.gz/{pin['revision']}"
files = []
with tarfile.open(fetch(url, pin['archive']), 'r|gz') as archive:
    for entry in archive:
        name = entry.name.partition('/')[2]
        if entry.isfile() and name.startswith('tests/cases/conformance/'):
            files.append(name)
if not files:
    raise ValueError('Missing TypeScript conformance inventory')
# The checker provides globalThis and undefined intrinsically. Cross-check the
# standard itself as well as declaration files, including prototype methods
# that language bindings may mark as legacy or omit altogether.
standard = dict(name='ECMA-262 global object and built-ins', version='16th edition, June 2025',
                url='https://262.ecma-international.org/16.0/', license='Ecma International',
                sha256='6a28f9423133ed7b7c59a40baf620c2740f12f0bc9c251042f2a85b9cc5ed713')
root = html.parse(str(fetch(standard['url'], standard['sha256'])))
members = {}
for title in root.xpath('//emu-clause[@id]/h1'):
    heading = ' '.join(title.text_content().split())
    match = re.match(r'^(19\.\d+\.\d+) (\w+)(?: \(|$)', heading)
    if not match:
        match = re.match(r'^((?:2\d|[B]\.2)\.[.\d]+) (?:get |set )?([A-Za-z]+[0-9]*[A-Za-z]*(?:\.prototype)?(?:\.\w+| \[ Symbol\.\w+ \]))(?: \(|$)', heading)
    if match:
        name = match[2].replace(' [ Symbol.', '.[Symbol.').replace(' ]', ']')
        # Specification placeholders stand for the concrete constructors in lib.es*.
        if name.startswith(('NativeError.', 'TypedArray.')):
            continue
        members[name] = standard['url'] + '#' + title.getparent().get('id')
if not {'globalThis', 'undefined', 'Array.prototype.map', 'Object.keys', 'Reflect'} <= members.keys():
    raise ValueError('Missing ECMA-262 globals')
print(json.dumps(dict(standard=standard, members=members, files=sorted(files), revision=pin['revision'], source=dict(
    name='TypeScript conformance files', version=pin['version'], url=url,
    sha256=pin['archive'], license='Apache-2.0'))))
