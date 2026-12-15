# Covers: stdlib.quopri builtin.bytearray builtin.memoryview
import quopri

print(quopri.HEX, quopri.ESCAPE, quopri.EMPTYSTRING, quopri.MAXLINESIZE)
for c in [b'=', b'_', b' ', b'\t', b'\r', b'Z', b'a', b'8', b'\xff']:
    print(quopri.quote(c), quopri.ishex(c), quopri.needsquoting(c, False, True))
print(quopri.unhex(s=b'3fA0'), quopri.quote(c=b'!'))
try:
    quopri.unhex(b'0?')
except AssertionError as error:
    print(str(error))
for make in [bytearray, memoryview]:
    print(quopri.encodestring(make(b'\xff= \t.')))
    print(quopri.decodestring(make(b'=AB=CD=ef')))
for s in [b'', b'\r\n', b'\r\na\r\n\n', b'\v\f\r\r\n\x85X', b'\na\nb\rc']:
    print(s.splitlines(), s.splitlines(keepends=True))
try:
    quopri.encodestring(memoryview(b'abcdef')[::2])
except BufferError as error:
    print(str(error))
