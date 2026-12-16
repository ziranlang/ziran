# Covers: stdlib.dataclasses
from dataclasses import dataclass, fields, field, FrozenInstanceError

@dataclass(frozen=True)
class Box:
    size: int
    label: str = field(init=False)

    def __post_init__(self):
        object.__setattr__(self, 'label', str(self.size))

    def __repr__(self):
        return 'box:' + self.label

box = Box(42)
print(box, issubclass(FrozenInstanceError, AttributeError))
try:
    box.name = 'changed'
except FrozenInstanceError as e:
    print(str(e))

@dataclass(eq=False, match_args=False)
class User:
    name: str

    def __init__(self, label):
        self.name = label.upper()

print(User('hi'), User('a') == User('a'), hasattr(User, '__match_args__'))
print([f.name for f in fields(User)])
