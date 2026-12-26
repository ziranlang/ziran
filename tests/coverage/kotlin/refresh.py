"""Inventory every named production in the pinned Kotlin parser grammar."""
import hashlib
import json
from pathlib import Path
import re
import urllib.request

REVISION = '0f762a2314a9304e4b3fc386b1aceef1d56c7e4c'
FILE = f'Kotlin/kotlin-spec/{REVISION}/grammar/src/main/antlr/KotlinParser.g4'
URL = 'https://github.com/' + FILE.replace('/kotlin-spec/', '/kotlin-spec/blob/')
with urllib.request.urlopen('https://raw.githubusercontent.com/' + FILE, timeout=30) as response:
    grammar = response.read()
digest = hashlib.sha256(grammar).hexdigest()
if digest != 'ad2ca8a1b82e5f6c583512281156f2dbb14a1d144f1a3ce341b5c781319520fc':
    raise ValueError('Unexpected Kotlin grammar revision')
features = []
for number, line in enumerate(grammar.decode().splitlines(), 1):
    if line.startswith('// SECTION: '):
        section = line.split(': ')[1]
    elif re.fullmatch('[a-z][a-zA-Z0-9]*', line.strip()) and not line.startswith(' '):
        features.append(dict(id='grammar/' + line, name=line, category=section, url=f'{URL}#L{number}'))
if len(features) != len(set(item['id'] for item in features)) or not features:
    raise ValueError('Invalid Kotlin rule inventory')
source = dict(name='Kotlin syntax grammar', version=REVISION, url=URL, sha256=digest,
              license='Kotlin specification, grammar rule identifiers')
inventory = {'$schema': '../inventory.schema.json', 'suite': 'kotlin', 'sources': [source],
             'features': features, 'excluded': []}
Path(__file__).with_name('inventory.json').write_text(json.dumps(inventory, indent=2) + '\n')
print(len(features), 'Kotlin parser rules')
