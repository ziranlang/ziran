# Covers: builtin.memoryview builtin.memoryview.cast
source = memoryview(b'\x01\x02\xfe\xff')
for cast in (source.cast, getattr(source, 'cast')):
    print(cast('h').tolist(), cast('b').tolist())
print(memoryview.cast(source, 'H').tolist())
print(memoryview.cast(source, shape=(2, 2), format='B').tolist())
print(getattr(memoryview, 'ca' + 'st')(source, 'h').tolist())
