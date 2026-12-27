# Covers: stdlib.dataclasses.fields stdlib.dataclasses.InitVar
# Reads: stdlib.dataclasses.Field.compare stdlib.dataclasses.Field.default stdlib.dataclasses.Field.default_factory stdlib.dataclasses.Field.hash stdlib.dataclasses.Field.init stdlib.dataclasses.Field.kw_only stdlib.dataclasses.Field.metadata stdlib.dataclasses.Field.name stdlib.dataclasses.Field.repr stdlib.dataclasses.Field.type stdlib.dataclasses.InitVar.type
import dataclasses as dc

@dc.dataclass
class Config:
    code: int
    name: str = dc.field(default='demo', repr=False, compare=False, hash=False, metadata={'tag': 'id'})
    flags: list = dc.field(default_factory=list, init=False, hash=True, kw_only=True)

for field in dc.fields(Config):
    print(field.name, field.type.__name__, field.init, field.repr, field.hash, field.compare, field.kw_only)
    print(field.default is dc.MISSING, field.default_factory is list, sorted(field.metadata.items()))
    if field.default_factory is list:
        print(field.default_factory())
    if field.default is not dc.MISSING:
        print(field.default)
argument = dc.InitVar[str]
print(argument.type is str)
