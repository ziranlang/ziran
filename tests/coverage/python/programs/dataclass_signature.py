# Covers: stdlib.dataclasses
from dataclasses import dataclass, field, KW_ONLY

@dataclass
class Options:
    a: int
    b: int
    c: int = 0
    _: KW_ONLY
    debug: bool

for args, kwargs in [((), {}), ((1, 2), {}), ((1,), {'a': 2}), ((1, 2), {'extra': 1}), ((1, 2, 3, 4), {}), ((1, 2, 3, 4), {'debug': False})]:
    try:
        Options(*args, **kwargs)
    except TypeError as exc:
        print(str(exc))
