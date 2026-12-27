# Covers: stdlib.os.mkdir stdlib.os.listdir stdlib.os.readlink stdlib.os.symlink stdlib.os.rename stdlib.os.rmdir stdlib.os.remove stdlib.os.fsencode stdlib.os.fsdecode
import os

base = b'raw'
print(os.mkdir(base))
for leaf in (b'\x80', b'\xed\xb0\x80', b'\xc3\xa9', b'\xf0\x9f', b'\xff'):
    os.mkdir(base + b'/' + leaf)
print(sorted(os.listdir(base)))
print(sorted([os.fsencode(name) for name in os.listdir('raw')]))
print(os.symlink(b'\xff', b'raw/link'), os.readlink(b'raw/link'))
print(os.fsencode(os.readlink('raw/link')))
print(os.rename(b'raw/link', b'raw/alias'), os.remove('raw/alias'))
for leaf in os.listdir(base):
    os.rmdir(os.fsdecode(base + b'/' + leaf))
with open(b'raw/\xfe', 'wb') as out:
    print(out.name, out.write(b'data'))
with open(os.fsdecode(b'raw/\xfe'), 'rb') as stream:
    print(stream.read(), os.listdir(base))
os.remove(b'raw/\xfe')
print(os.listdir(base), os.rmdir(base))
