# Covers: stdlib.pkgutil
import math
import json
import pkgutil
import xml.sax
from pkgutil import resolve_name

for name, expected in [('math', math), ('math:', math), ('math.pi', math.pi),
                       ('json:loads', json.loads), ('xml.sax', xml.sax),
                       ('xml.sax:ContentHandler', xml.sax.ContentHandler),
                       ('xml.sax.ContentHandler.characters', xml.sax.ContentHandler.characters)]:
    print(name, resolve_name(name) is expected)
for name in ('', ':', '9abc', 'math::pi', 'math.+', '.math', 'math:pi.', 'math:2',
             'a.1a', 'nosuchpkg:x', 'math:not_present'):
    try:
        print(pkgutil.resolve_name(name))
    except (ValueError, ImportError, AttributeError) as error:
        print(name, type(error).__name__)
print(resolve_name('math:pi\n') == math.pi)
for name in ('π.x', 'math:ñ', 'math:٣', 'math:🐍', 'math.1d', 'json::', 'math\n.pi'):
    try:
        resolve_name(name)
    except (ValueError, ImportError, AttributeError) as error:
        print(repr(name), type(error).__name__)
