"""Refresh with python3 -I -S to exclude user and site startup additions."""
import builtins
import hashlib
import importlib
import json
from pathlib import Path
import re
import sys
import site
import tkinter
from tkinter import ttk
from urllib.request import urlopen

if sys.version_info[:3] != (3, 13, 5) or not sys.flags.no_site or not sys.flags.isolated:
    raise SystemExit('Use CPython 3.13.5 with -I -S')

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
DOCS = 'https://docs.python.org/3.13/library/'


def names(prefix, category, items, url):
    # Hash the sorted public names. The CPython distribution includes names
    # unavailable on this platform in sys.stdlib_module_names.
    ordered = sorted(set(items))
    manifest = ('\n'.join(ordered) + '\n').encode()
    inventory['sources'].append(dict(name=category + ' name list', version='Python 3.13.5',
                                     url=url, sha256=hashlib.sha256(manifest).hexdigest(),
                                     license=inventory['sources'][0]['license']))
    for name in ordered:
        key = f'{prefix}.{name}'
        link = url
        if prefix == 'builtin' and '.' not in name and isinstance(getattr(builtins, name), type) and issubclass(getattr(builtins, name), BaseException):
            link = DOCS + 'exceptions.html#' + name
        elif prefix == 'stdlib':
            link = 'https://docs.python.org/3.13/py-modindex.html'
        features.append(dict(id=key, name=key, category=category, url=link))


# Install CPython's documented site builtins without running third-party .pth files.
site.setquit()
site.setcopyright()
site.sethelper()
names('builtin', 'Builtins', (n for n in dir(builtins) if not n.startswith('_') or n in {'__import__', '__build_class__', '__debug__'}), DOCS + 'functions.html')
names('builtin', 'Builtin members',
      (f'{name}.{member}' for name, value in vars(builtins).items()
       if not name.startswith('_') and isinstance(value, type)
       for member in dir(value) if not member.startswith('_')), DOCS + 'stdtypes.html')
names('stdlib', 'Standard library modules', sys.stdlib_module_names, DOCS + 'sys.html#sys.stdlib_module_names')
names('tkinter', 'Tkinter exports', tkinter.__all__, DOCS + 'tkinter.html')
names('ttk', 'Themed Tk exports', ttk.__all__, DOCS + 'tkinter.ttk.html')
# Keep this list independent of adapter availability. Removing an implementation
# must never remove its upstream names from the denominator.
MODULES = """
abc argparse array asyncio base64 binascii bisect calendar cmath codecs collections
collections.abc colorsys configparser contextlib contextvars copy copyreg csv dataclasses
datetime dbm dbm.dumb decimal difflib encodings enum errno filecmp fileinput fnmatch
fractions functools genericpath getopt gettext glob graphlib gzip hashlib heapq hmac html io
ipaddress itertools json keyword linecache math mimetypes ntpath nturl2path numbers operator
os os.path pathlib pickle pickletools plistlib posixpath pprint pyexpat queue quopri random
re reprlib sched secrets shelve shlex shutil stat statistics string struct sys tabnanny
tarfile textwrap time tkinter tkinter.messagebox tkinter.ttk token tokenize tomllib types
typing urllib urllib.parse uuid wave wsgiref wsgiref.headers wsgiref.util xml xml.etree
xml.etree.ElementTree xml.parsers xml.parsers.expat xmlrpc xmlrpc.client zipapp zipfile zlib
""".split()
for module in MODULES:
    reference = importlib.import_module(module)
    exports = set(getattr(reference, '__all__', dir(reference)))
    members = set()
    for export in sorted(exports):
        if export.startswith('_'):
            continue
        if module not in ('tkinter', 'tkinter.ttk'):
            members.add(export)
        obj = getattr(reference, export, None)
        if isinstance(obj, type):
            members.update(export + '.' + key for key in dir(obj) if not key.startswith('_'))
    if members:
        names('stdlib.' + module, module, members, 'https://docs.python.org/3.13/py-modindex.html')

for name, url in [('numpy', 'https://numpy.org/doc/stable/'), ('requests', 'https://requests.readthedocs.io/'),
                  ('PIL', 'https://pillow.readthedocs.io/'), ('yaml', 'https://pyyaml.org/wiki/PyYAMLDocumentation')]:
    features.append(dict(id='package.' + name, name=name, category='Selected packages', url=url))

Path(__file__).with_name('inventory.json').write_text(json.dumps(inventory, indent=2) + '\n')
