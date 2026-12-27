# Covers: stdlib.dataclasses stdlib.dataclasses.MISSING
from dataclasses import dataclass, field, fields, is_dataclass, MISSING

@dataclass
class Packet:
    name: str
    items: list[int] = field(default_factory=list)
    size: int = field(init=False)
    secret: str = field(default='key', repr=False, compare=False, metadata={'private': True})

    def __post_init__(self):
        self.size = len(self.items)

p = Packet('first', [1, 2])
q = Packet(name='second')
r = Packet('second', secret='hidden')
print(p, q == r, p != q, is_dataclass(p), is_dataclass(Packet), is_dataclass(int))
q.items.append(3)
print(q, r, q == r)
print([(f.name, f.init, f.default is MISSING, f.default_factory is list) for f in fields(p)])
print(fields(Packet)[-1].metadata['private'], Packet.__match_args__)
