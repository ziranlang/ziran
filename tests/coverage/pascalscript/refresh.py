"""Extract the complete public token vocabulary, excluding the EOF sentinel."""
import hashlib
import json
from pathlib import Path
import urllib.request

REVISION = '20c4c18f8b73f9b27cd912751ee3e01070158101'
FILE = f'{REVISION}/Source/uPSUtils.pas'
URL = 'https://github.com/remobjects/pascalscript/blob/' + FILE
with urllib.request.urlopen('https://raw.githubusercontent.com/remobjects/pascalscript/' + FILE,
                            timeout=30) as response:
    data = response.read()
digest = hashlib.sha256(data).hexdigest()
if digest != 'f334450e2336302d514ec78bae5498fc9a7f17c7c664d13edf81660d38a9ee92':
    raise ValueError('Unexpected Pascal Script token source')
lines = data.decode('latin1').splitlines()
start = lines.index('  TPSPasToken = (') + 1
features = []
for index in range(start, lines.index('    );', start)):
    token = lines[index].split('//')[0].strip().rstrip(',')
    if not token or token == 'CSTI_EOF':
        continue
    prefix, name = token.split('_')
    category = {'CSTII': 'Keywords', 'CSTIINT': 'Trivia', 'CSTI': 'Symbols'}[prefix]
    if name in ('Identifier', 'Integer', 'Real', 'String', 'Char', 'HexInt'):
        category = 'Identifiers and literals'
    features.append(dict(id=name.lower(), name=name, category=category, url=f'{URL}#L{index + 1}'))
if not features or len(set(item['id'] for item in features)) != len(features):
    raise ValueError('Invalid token inventory')
source = dict(name='RemObjects Pascal Script TPSPasToken', version=REVISION, url=URL,
              sha256=digest, license='RemObjects Pascal Script, token identifiers only')
inventory = {'$schema': '../inventory.schema.json', 'suite': 'pascalscript',
             'sources': [source], 'features': features, 'excluded': []}
Path(__file__).with_name('inventory.json').write_text(json.dumps(inventory, indent=2) + '\n')
print(len(features), 'Pascal Script tokens')
