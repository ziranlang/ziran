# Covers: stdlib.typing stdlib.dataclasses
from dataclasses import dataclass, fields
from typing import ClassVar, Optional, List, get_type_hints, get_origin, get_args

@dataclass
class Label:
    count: ClassVar[int] = 0
    text: str
    codes: Optional[List[int]] = None

one = Label('x')
print(one, one.count, [f.name for f in fields(Label)])
hints = get_type_hints(Label)
print(hints, get_origin(hints['count']) is ClassVar)
print(get_args(hints['codes']), get_origin(List[str]) is list)
