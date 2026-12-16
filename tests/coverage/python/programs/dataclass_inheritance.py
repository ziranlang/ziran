# Covers: stdlib.dataclasses
from dataclasses import dataclass, field, KW_ONLY, InitVar, fields, replace

@dataclass
class Base:
    key: int
    _: KW_ONLY
    source: str = 'disk'

@dataclass
class Record(Base):
    key: str
    scale: InitVar[int]
    values: list = field(default_factory=list)
    total: int = field(init=False)

    def __post_init__(self, scale):
        self.total = scale * sum(self.values)

row = Record('a', 3, [2, 4], source='ram')
print(row, row.__match_args__, [f.name for f in fields(row)])
print(replace(row, scale=4))
try:
    replace(row, key='b')
except TypeError as e:
    print(str(e))
try:
    replace(row, scale=4, total=1)
except TypeError as e:
    print(str(e))
