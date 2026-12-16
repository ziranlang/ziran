# Covers: stdlib.enum
from enum import Enum, auto

class Pair(Enum):
    FIRST = (1, 'a')
    SECOND = (2, 'b')
    SAME = (1, 'a')

    def __init__(self, key, text):
        self.key = key
        self.text = text

print(Pair((1, 'a')), Pair.SECOND.key, Pair.SECOND.text, Pair.SAME is Pair.FIRST)
Pair.FIRST._add_alias_('ALSO')
Pair.SECOND._add_value_alias_(42)
print(Pair['ALSO'].name, Pair(42).value, list(Pair), list(Pair.__members__))
try:
    Pair.FIRST._add_alias_('SECOND')
except NameError as error:
    print(str(error))
try:
    Pair.FIRST._add_value_alias_(42)
except ValueError as error:
    print(str(error))
