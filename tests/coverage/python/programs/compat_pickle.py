# Covers: stdlib._compat_pickle
import _compat_pickle as c
from _compat_pickle import IMPORT_MAPPING, NAME_MAPPING
print('named-imports', IMPORT_MAPPING is c.IMPORT_MAPPING,
      NAME_MAPPING is c.NAME_MAPPING)
for name in ['IMPORT_MAPPING','REVERSE_IMPORT_MAPPING','NAME_MAPPING','REVERSE_NAME_MAPPING']:
    table = getattr(c, name)
    print(name, len(table))
    for key, value in table.items():
        print(key, value)
for name in ['PYTHON2_EXCEPTIONS','MULTIPROCESSING_EXCEPTIONS','PYTHON3_OSERROR_EXCEPTIONS','PYTHON3_IMPORTERROR_EXCEPTIONS']:
    print(name, getattr(c, name))
print(c.NAME_MAPPING[('__builtin__', 'xrange')])
print(c.REVERSE_NAME_MAPPING[('builtins', 'FileNotFoundError')])
print(c.IMPORT_MAPPING['StringIO'], c.REVERSE_IMPORT_MAPPING.get('io'))
c.NAME_MAPPING[('__builtin__', 'xrange')] = ('probe', 'value')
print(c.NAME_MAPPING.get(('__builtin__', 'xrange')), len(c.NAME_MAPPING))
del c.NAME_MAPPING[('__builtin__', 'xrange')]
print(('__builtin__', 'xrange') in c.NAME_MAPPING)
try:
    c.NAME_MAPPING[('__builtin__', 'xrange')]
except KeyError as exc:
    print(type(exc).__name__)

for name in ['PYTHON2_EXCEPTIONS', 'MULTIPROCESSING_EXCEPTIONS',
             'PYTHON3_OSERROR_EXCEPTIONS', 'PYTHON3_IMPORTERROR_EXCEPTIONS']:
    print('tuple-type', name, isinstance(getattr(c, name), tuple))
