# Covers: stdlib.enum.verify stdlib.enum.unique stdlib.enum.EnumMeta stdlib.enum.EnumType stdlib.enum.ReprEnum stdlib.enum.StrEnum
import enum as e


@e.verify(e.UNIQUE, e.CONTINUOUS)
class Priority(e.IntEnum):
    LOW = 1
    MID = 2
    HIGH = 3


@e.verify(e.NAMED_FLAGS)
class Access(e.Flag):
    READ = 1
    WRITE = 2
    ALL = READ | WRITE


class Alias(e.Enum):
    ONE = 1
    SAME = 1


class Gap(e.Enum):
    A = 1
    B = 5


class FlagGap(e.Flag):
    A = 2
    C = 16


class Both(e.Flag):
    A = 1
    BC = 7
    BD = 11


print(e.EnumType is e.EnumMeta, isinstance(Priority, e.EnumType))
print(issubclass(Priority, e.ReprEnum), issubclass(e.EnumCheck, e.StrEnum))
print(e.unique(Priority) is Priority, e.verify(e.NAMED_FLAGS)(Access) is Access)
print(Priority.MID.value, Access.ALL.value)
for verify, cls in ((e.unique, Alias), (e.verify(e.UNIQUE), Alias),
                    (e.verify(e.CONTINUOUS), Gap), (e.verify(e.CONTINUOUS), FlagGap),
                    (e.verify(e.NAMED_FLAGS), Both), (e.verify(e.UNIQUE), int)):
    try:
        verify(cls)
    except (ValueError, TypeError) as error:
        print(type(error).__name__, str(error))
