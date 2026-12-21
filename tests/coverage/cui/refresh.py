"""Add the pinned public CUI headers to the separately versioned ZX binding."""
import hashlib
import json
from pathlib import Path
import re
import subprocess

HERE = Path(__file__).resolve().parent
UPSTREAM = HERE.parents[2] / 'modules/cui/upstream/include/cui'
REVISION = '5f1f2f0439cbe31f2b42175553859ded51610ac4'
path = HERE / 'inventory.json'
data = json.loads(path.read_text())
data['sources'] = data['sources'][:1]
data['features'] = [f for f in data['features'] if not f['id'].startswith('upstream/')]
seen = set()
for header in sorted(UPSTREAM.glob('*.h')):
    raw = header.read_bytes()
    url = f'https://github.com/yappologistic/CUI/blob/{REVISION}/include/cui/{header.name}'
    data['sources'].append(dict(name=header.name, version=REVISION, url=url,
                                sha256=hashlib.sha256(raw).hexdigest(), license='MIT'))
    def add(name, line):
        if name not in seen and not name.startswith(('cui__', 'CUI__')):
            seen.add(name)
            data['features'].append(dict(id='upstream/' + name, name=name,
                category=header.name, url=f'{url}#L{line}'))

    for number, line in enumerate(raw.decode().splitlines(), 1):
        macro = re.match(r'^#\s*define\s+((?:cui|CUI)_\w+)(?:\(|\s+\S)', line)
        if macro:
            add(macro[1], number)
    ast = json.loads(subprocess.check_output([
        'clang', '-x', 'c', '-std=c99', '-Xclang', '-ast-dump=json', '-fsyntax-only', header]))
    for node in ast['inner']:
        loc = node.get('loc', {})
        if 'offset' not in loc or 'includedFrom' in loc:
            continue
        name = node.get('name', '')
        line = raw.count(b'\n', 0, loc['offset']) + 1
        if node['kind'] in ('FunctionDecl', 'TypedefDecl', 'VarDecl') and name.startswith('cui_'):
            add(name, line)
        for member in node.get('inner', []):
            key = member.get('name', '')
            if member['kind'] == 'EnumConstantDecl' and key.startswith('CUI_'):
                add(key, member['loc'].get('line', line))
            if member['kind'] == 'FieldDecl' and name.startswith('cui_') and key and not key.startswith('_'):
                add(name + '.' + key, member['loc'].get('line', line))
if 'cui_create' not in seen or 'cui_sw_create' not in seen:
    raise ValueError('Missing CUI headers')
path.write_text(json.dumps(data, indent=2) + '\n')
