# Covers: stdlib.enum
from enum import Enum, EnumMeta, EnumType, auto

class Color(Enum):
    RED = auto()
    GREEN = 4
    BLUE = auto()
    ALIAS = 4

    def describe(self):
        return (self.name, self.value)

print(Color, Color.RED, repr(Color.BLUE), Color.BLUE.describe())
print(Color(4) is Color.ALIAS, Color(Color.GREEN) is Color.GREEN, Color['ALIAS'].name)
print(len(Color), list(Color), list(reversed(Color)), list(Color.__members__))
print(isinstance(Color, EnumType), EnumMeta is EnumType, isinstance(Color.BLUE, Enum))
print(Color.RED in Color, 1 in Color, 2 in Color, 'GREEN' in Color)
print(Color.__members__['ALIAS'] is Color.GREEN, Color.GREEN == 4)
for item in [Color.GREEN, Color.RED, Color.ALIAS]:
    match item:
        case Color.GREEN:
            print('green')
        case Color(name=s):
            print(s)
