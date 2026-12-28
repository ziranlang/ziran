# Covers: stdlib.encodings.codecs stdlib.encodings.sys
import codecs
import sys
import encodings
from encodings import codecs as registry, sys as system

print(encodings.codecs is registry is codecs, encodings.sys is system is sys)
for name, value in [('utf-8', 'café 🐍'), ('ascii', 'hello'), ('latin-1', 'été')]:
    codec = encodings.codecs.lookup(name)
    raw, size = codec.encode(value)
    print(codec.name, raw, size, codec.decode(raw))
    print(registry.lookup(name) is codecs.lookup(name))
codec = registry.lookup(encodings.sys.getfilesystemencoding())
raw = b'name-\x80-\xff'
errors = encodings.sys.getfilesystemencodeerrors()
print(codec.encode(codec.decode(raw, errors)[0], errors)[0] == raw)
