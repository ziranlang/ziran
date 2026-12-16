# Covers: builtin.str builtin.bytes
for value in ['ascii', 'é', '🌟']:
    print(list(str(value).encode()), list(value.encode('latin-1', errors='replace')))
    print(bytes(value.encode()).decode(), bytearray(value.encode()).decode('utf-8'))
print(b'\xff'.decode('latin-1'), b'a\xffb'.decode(encoding='ascii', errors='replace'))
class Transform:
    def encode(self, value):
        return value+1
    def decode(self, value):
        return value-1
print(Transform().encode(10), Transform().decode(9))
