# Covers: builtin.repr builtin.slice
import re
for x in (zip([1]), map(str, []), filter(None, []), enumerate([]), reversed([1]), iter([]), iter(()), iter({}), iter(set()), iter('a'), iter(range(2)), {}.items().__iter__(), iter(b'a'), slice, zip, map, enumerate, iter, len, type, object, int, range, reversed, filter, property, staticmethod):
    print(re.sub('0x[0-9a-f]+', '0x', repr(x)), type(x).__name__)
s=slice(1,5)
print(s, type(s), s==slice(1,5), s.indices(3), [1,2,3][s], isinstance(s, slice), type(s).__name__)
class G:
    def __getitem__(self, i): return i
print(G()[1:2], G()[::2, 3], G()[...])
