# Covers: stdlib.pickle
# Calls: stdlib.pickle.Unpickler.find_class
import pickle
import io

for protocol in range(6):
    reader = pickle.Unpickler(io.BytesIO(pickle.dumps([2], protocol)))
    print(reader.load())
    for name, kind in [('str', str), ('bool', bool), ('complex', complex), ('tuple', tuple),
                       ('dict', dict), ('frozenset', frozenset), ('bytearray', bytearray)]:
        print(name, reader.find_class('builtins', name) is kind)
    print(reader.find_class('builtins', 'list') is list)
    print(reader.find_class('builtins', 'int') is int)
    print(reader.find_class('builtins', 'ValueError') is ValueError)
    try:
        reader.find_class('builtins', 'no_such_class')
    except AttributeError as exc:
        print(exc)
for fix in [True, False]:
    u = pickle.Unpickler(io.BytesIO(), fix_imports=fix)
    try:
        print(u.find_class('__builtin__', 'long') is int)
    except ModuleNotFoundError as e:
        print(e)

stream = io.BytesIO(pickle.dumps(None, 5) + pickle.dumps(bytearray(), 0))
reader = pickle.Unpickler(stream)
print(reader.load(), reader.load())
