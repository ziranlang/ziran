# Covers: builtin.set builtin.dict builtin.tuple builtin.reversed builtin.chr builtin.ord builtin.repr stdlib.builtins
import builtins
from builtins import len as length
print(sorted(set([2, 1, 1])), dict([('a', 4)]), tuple(reversed([1, 2, 3])))
print(repr('water'), chr(128013), ord('🐍'))
print(repr("'\x00\x08\t\r\n\x7f\x85\xa0\xad\u2028\u200d\ue000\U000f0000🐍"))
print(["'", '"', 'café', '\\', ' '])

len = 0
print(builtins.__name__, builtins.len([4, 7]), length('water'), len)
print(builtins.int is int, builtins.ValueError is ValueError, builtins.hex(255))
