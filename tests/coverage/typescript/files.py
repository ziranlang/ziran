"""List conformance inputs independently of diagnostic adapter eligibility."""
import json
from pathlib import Path
import sys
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
print(json.dumps(dict(files=sorted(files), revision=pin['revision'], source=dict(
    name='TypeScript conformance files', version=pin['version'], url=url,
    sha256=pin['archive'], license='Apache-2.0'))))
