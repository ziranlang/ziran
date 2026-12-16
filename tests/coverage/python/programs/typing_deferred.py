# Covers: stdlib.dataclasses stdlib.typing
from __future__ import annotations
from typing import ClassVar
from dataclasses import dataclass, InitVar, KW_ONLY, field, fields

@dataclass
class Note:
    label: ClassVar[str] = 'item'
    value: int
    _: KW_ONLY
    multiplier: InitVar[int] = 1
    size: int = field(init=False)

    def __post_init__(self, multiplier):
        self.size = self.value * multiplier

x = Note(5, multiplier=4)
print(x, x.label, Note.__match_args__, [(f.name, f.type) for f in fields(x)])
