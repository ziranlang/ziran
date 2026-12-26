# Covers: stdlib.collections.abc.ByteString.count stdlib.collections.abc.ByteString.index stdlib.collections.abc.MutableSequence.append stdlib.collections.abc.MutableSequence.clear stdlib.collections.abc.MutableSequence.count stdlib.collections.abc.MutableSequence.extend stdlib.collections.abc.MutableSequence.index stdlib.collections.abc.MutableSequence.insert stdlib.collections.abc.MutableSequence.pop stdlib.collections.abc.MutableSequence.remove stdlib.collections.abc.MutableSequence.reverse stdlib.collections.abc.Sequence.count stdlib.collections.abc.Sequence.index
from collections import abc, UserList

values = UserList([3, 2, 1, 3])
print(abc.Sequence.count(values, 3), abc.Sequence.index(values, 3, 1))
abc.MutableSequence.append(values, 0)
abc.MutableSequence.extend(values, [5, 3])
abc.MutableSequence.reverse(values)
print(values.data, abc.MutableSequence.count(values, 3), abc.MutableSequence.index(values, 3))
abc.MutableSequence.remove(values, 2)
print(abc.MutableSequence.pop(values, 0), values.data)
abc.MutableSequence.clear(values)
print(len(values))
try:
    abc.MutableSequence.insert(values, 0, 9)
except IndexError as error:
    print(type(error).__name__, error.args)
print(abc.ByteString.count(b'abca', 97), abc.ByteString.index(b'abca', 97, 1))
