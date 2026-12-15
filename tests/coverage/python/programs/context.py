# Covers: With builtin.RuntimeError builtin.None builtin.True
class Manager:
    def __enter__(self):
        print('enter')
        return 42
    def __exit__(self, kind, value, trace):
        print('exit', kind is None)
        return True
with Manager() as value:
    print(value)
    raise RuntimeError('caught')
print('after')
