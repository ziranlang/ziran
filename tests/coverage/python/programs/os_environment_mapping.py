# Covers: stdlib.os.environ stdlib.os.environb stdlib.os.supports_bytes_environ
from collections.abc import MutableMapping
import os
from os import environ, environb

key = 'ZX_ENV_MAP_01BB'
raw = os.fsencode(key)
print(os.supports_bytes_environ, isinstance(environ, MutableMapping), type(environ).__name__)
print(environ is os.environ, environb is os.environb, len(environ) == len(environb))
print(environ.get('PATH') == os.getenv('PATH'), ('PATH' in environ) == (b'PATH' in environb))
size = len(environ)
environ[key] = 'α=β'
print(environb[raw], os.getenv(key=key), len(environb) - size)
print(key in list(environ), (raw, os.fsencode('α=β')) in environb.items())
snapshot = environ.copy()
environb[raw] = b'\xffabc'
print(snapshot[key], os.fsencode(environ[key]), os.getenvb(raw))
os.putenv(key, 'direct')
print(environb[raw], os.getenvb(raw))
os.unsetenv(key)
print(environ.setdefault(key, 'ignored') == os.fsdecode(b'\xffabc'))
print(environb.pop(raw), key in environ, os.getenv(key, 'missing'))
print(environ.setdefault(key, ''), os.getenvb(raw, b'missing'))
environ.update({key: 'another'})
print((environ | {key: 'right'})[key], ({key: 'left'} | environ)[key])
environ |= {key: 'last'}
print(environb[raw])
del environb[raw]
print(len(environ) == size, os.getenvb(raw), environb.get(raw, 'gone'))
for mapping, name in ((environ, key), (environb, raw), (environ, raw), (environb, key)):
    try:
        print(mapping[name])
    except (TypeError, KeyError) as error:
        print(type(error).__name__, str(error))
for mapping, name, value in ((environ, key, b'x'), (environb, raw, 'x'),
                             (environ, 'has=equals', 'x'), (environ, key, 'a\0b')):
    try:
        mapping[name] = value
    except (TypeError, ValueError) as error:
        print(type(error).__name__, str(error))
environb[b'PATH'] = b'a:b::c'
print(os.get_exec_path(), os.get_exec_path(environ), os.get_exec_path(environb))
del environ['PATH']
print(os.get_exec_path() == os.defpath.split(os.pathsep), os.getenv('PATH'))
