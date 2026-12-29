"""Inventory all named productions in the pinned Go language specification."""
import hashlib
import json
from pathlib import Path
import re
import subprocess

version = 'go1.27.4'
root = Path(subprocess.check_output(['go', 'env', 'GOROOT'], text=True).strip())
spec = (root / 'doc/go_spec.html').read_bytes()
digest = hashlib.sha256(spec).hexdigest()
if digest != 'a249c493e0ad58ccfeac8081426d5b0e77f92b9761b95548f85c9e4d23d0a753':
    raise SystemExit('Expected the Go 1.27.4 specification')
url = f'https://github.com/golang/go/blob/{version}/doc/go_spec.html'
features = []
inside = False
for line, text in enumerate(spec.decode().splitlines(), 1):
    if '<pre class="ebnf">' in text:
        inside = True
    if '</pre>' in text:
        inside = False
    match = re.match(r'^(\w+)\s*=', text)
    if inside and match:
        name = match[1]
        features.append(dict(id=f'grammar/{name}', name=name, category='grammar',
                             url=f'{url}#L{line}'))
if not features or len({f['id'] for f in features}) != len(features):
    raise SystemExit('Missing or duplicate productions')
inventory = {'$schema': '../inventory.schema.json', 'suite': 'go', 'sources': [
    dict(name='The Go Programming Language Specification', version=version,
         url=url, sha256=digest, license='BSD-3-Clause, grammar rule identifiers')],
    'features': features, 'excluded': []}
Path(__file__).with_name('inventory.json').write_text(json.dumps(inventory, indent=2) + '\n')
print(len(features), 'Go grammar rules')
