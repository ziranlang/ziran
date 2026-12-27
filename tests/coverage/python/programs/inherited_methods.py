# Covers: builtin.str.partition builtin.str.rpartition builtin.str.maketrans builtin.int.from_bytes
class Label(str):
    pass


class Index(int):
    pass


value = Label('label')
print(value.partition('!')[0] is value, value.rpartition('!')[2] is value)
print(value.partition('b'), value.rpartition('a'))
print(Label.capitalize(value), Label.upper('ok'), str.maketrans('a', 'b') == Label.maketrans('a', 'b'))
print(Index.bit_count(Index(7)), type(Index.from_bytes(b'\x01')).__name__, int.from_bytes(b'\x02'))
print(str.partition(value, 'b'), str.rpartition(value, 'l'))
