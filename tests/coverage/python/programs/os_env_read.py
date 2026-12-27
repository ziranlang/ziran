# Covers: stdlib.os.getenv stdlib.os.getenvb stdlib.os.get_exec_path
import os

marker = object()
for key in ('', 'PATH=', 'PY\0KEY', 'ZX_TEST_MISSING_76E491', '∑missing'):
    print(os.getenv(key), os.getenv(key=key, default=marker) is marker)
    print(os.getenvb(os.fsencode(key)), os.getenvb(key=os.fsencode(key), default=marker) is marker)
for bad in (0, None, b'PATH', bytearray(b'PATH')):
    try:
        print(os.getenv(bad))
    except TypeError as error:
        print(str(error))
for bad in (0, None, 'PATH', bytearray(b'PATH')):
    try:
        print(os.getenvb(bad))
    except TypeError as error:
        print(str(error))

path = os.getenv('PATH')
raw = os.getenvb(b'PATH')
print(path == (None if raw is None else os.fsdecode(raw)))
print(os.get_exec_path() == os.getenv('PATH', os.defpath).split(os.pathsep))
for env in ({}, {'PATH': ''}, {'PATH': ':a::b:'}, {'PATH': '/one:τ:/three'},
            {b'PATH': b'\xff:/bin::'}, {'PATH': b'a:b'}, {b'PATH': 'txt:path'},
            {'PATH': None}, {'PATH': None, b'PATH': b'override'},
            {'PATH': 'here', b'PATH': b'there'}, {'PATH': 1}):
    try:
        print(os.get_exec_path(env=env))
    except (ValueError, AttributeError) as error:
        print(type(error).__name__, str(error))


class Environment:
    def __init__(self, contents):
        self.items = contents

    def get(self, name):
        print('get', name)
        if self.items == 'bytes':
            raise TypeError('bytes only')
        return self.items.get(name)

    def __getitem__(self, name):
        print('item', name)
        if self.items == 'bytes':
            return b'via:bytes'
        if self.items == {}:
            raise TypeError('text only')
        return self.items[name]


for mapping in ({'PATH': 'dir:another'}, {b'PATH': b'bin::lib'}, {}, 'bytes',
                {'PATH': 'a', b'PATH': None}):
    try:
        print(os.get_exec_path(Environment(mapping)))
    except ValueError as error:
        print(str(error))

for call in (lambda: os.getenv(), lambda: os.getenv('a', 2, 3),
             lambda: os.getenvb(b'a', key=b'b'), lambda: os.getenv(unknown=True),
             lambda: os.get_exec_path(1, 2), lambda: os.get_exec_path(bad=2)):
    try:
        print(call())
    except TypeError as error:
        print(str(error))
