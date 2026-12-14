"""Pin the complete statement, expression, pattern and operator alternatives."""
import hashlib
import json
from pathlib import Path
import re
from urllib.request import urlopen

URL = 'https://raw.githubusercontent.com/python/cpython/v3.13.5/Parser/Python.asdl'
GROUPS = {'stmt': 'Statements', 'expr': 'Expressions', 'pattern': 'Patterns',
          'operator': 'Binary operators', 'unaryop': 'Unary operators',
          'boolop': 'Boolean operators', 'cmpop': 'Comparisons'}
source = urlopen(URL, timeout=30).read()
grammar = re.sub(r'--[^\n]*', '', source.decode())
features = []
for group, category in GROUPS.items():
    body = re.search(rf'^    {group} = (.*?)(?=^    \w+ = |^}})', grammar, re.S | re.M)[1]
    for alternative in body.split('|'):
        name = re.match(r'\s*(\w+)', alternative)[1]
        features.append({'id': name, 'name': name, 'category': category,
                         'url': f'https://docs.python.org/3.13/library/ast.html#ast.{name}'})
inventory = {'$schema': '../inventory.schema.json', 'suite': 'python',
             'sources': [{'name': 'CPython abstract grammar', 'version': 'Python 3.13.5',
                          'url': URL, 'sha256': hashlib.sha256(source).hexdigest(),
                          'license': 'Python Software Foundation License Version 2'}],
             'features': features, 'excluded': []}
Path(__file__).with_name('inventory.json').write_text(json.dumps(inventory, indent=2) + '\n')
