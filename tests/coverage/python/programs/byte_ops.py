# Covers: Add Mult builtin.BufferError
s = bytearray(b'abc')
copy = s + s
print(b'!' + s, s + b'!', copy)
s[1] = 65
with memoryview(s) as source:
    print(copy, s + memoryview(b'xy'), b':' + source)
print(s * 2, 3 * s, s * -2)
for left in (b'x', bytearray(b'y')):
    for right in (memoryview(b'abc')[::2], 'bad', 123):
        try:
            print(left + right)
        except (TypeError, BufferError) as error:
            print(type(error).__name__, str(error))
alias = s
s += b'.'
s *= 2
print(alias is s, alias)
with memoryview(s) as view:
    try:
        s += b'!'
    except BufferError:
        print('exported', view.tobytes())
print(b':' + memoryview(s))
s += b'!'
print(s)
with memoryview(s) as saved:
    print(b'=' + saved, saved.tolist())
    try:
        s.append(1)
    except BufferError as exc:
        print(str(exc))

class Keeper:
    def __add__(self, other):
        return other

retained = Keeper() + memoryview(s)
print(retained.tobytes())
retained.release()
