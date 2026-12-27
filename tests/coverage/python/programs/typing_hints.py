# Covers: stdlib.typing stdlib.typing.Final stdlib.typing.override
# Calls: stdlib.typing.no_type_check
from typing import Annotated, Final, get_type_hints, cast, final, override, no_type_check

class Base:
    ident: Annotated[int, 'positive']

    def name(self):
        return 'base'

@final
class Child(Base):
    label: Final[str] = 'child'

    @override
    def name(self):
        return self.label

def convert(value: Annotated[str, 'id']) -> int:
    return int(value)

print(get_type_hints(Base), get_type_hints(Child), get_type_hints(Child, include_extras=True))
print(get_type_hints(convert), get_type_hints(convert, include_extras=True))
print(Child.__final__, Child.name.__override__, cast(str, 4) == 4)
print(no_type_check(convert) is convert, get_type_hints(convert))
