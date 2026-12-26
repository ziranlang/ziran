# Covers: stdlib.enum
# Calls: stdlib.enum.Enum stdlib.enum.auto stdlib.enum.member stdlib.enum.nonmember
from enum import Enum, unique, auto, member, nonmember

Status = Enum('Status', 'WAITING, READY DONE', start=3)
Kind = Enum('Kind', {'A': 9, 'B': 8, 'OTHER': 9})
Tone = Enum('Tone', [('LOW', 'l'), ('HIGH', 'h')], module='music')
print(Status, Status.READY, list(Status), Status.__module__)
print(Kind.OTHER is Kind.A, list(Kind.__members__.items()), Kind(8))
print(Tone.__module__, Tone('h').name, repr(Tone.LOW))

@unique
class Priority(Enum):
    caption = nonmember('level')
    LOW = auto()
    HIGH = member(9)

print(Priority.caption, Priority.LOW.value, Priority.HIGH.value, list(Priority))
