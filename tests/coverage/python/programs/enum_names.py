# Covers: stdlib.enum
from enum import Enum, auto

class Level(Enum):
    FIRST = auto()
    LOW = FIRST
    NEXT = auto()

    @classmethod
    def _missing_(cls, value):
        if value == 0:
            return cls.FIRST
        return None

print(Level.LOW.name, Level.LOW is Level.FIRST, Level.NEXT.value)
print(Level(0), list(Level.__members__), Level.NEXT == Level.FIRST)
for attr in ('name', 'value'):
    try:
        setattr(Level.FIRST, attr, 9)
    except AttributeError as error:
        print(str(error))
