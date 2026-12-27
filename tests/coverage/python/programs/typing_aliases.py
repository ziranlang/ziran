# Covers: stdlib.typing stdlib.types stdlib.types.UnionType
import typing as t
import types

for hint in (int, list[str], t.Dict[str, int], t.Optional[str], t.Union[int, str, int],
             t.Literal['read', 'write', 'read'], t.Annotated[int, 'positive'], int | str):
    print(hint, t.get_args(hint), t.get_origin(hint) is types.UnionType, t.get_origin(hint) is t.Union)
print(t.Union[str, int] == t.Union[int, str], t.Union[int, str] == int | str)
print(t.Optional[int] == t.Union[int, None], t.get_origin(t.Tuple) is tuple)
print(t.get_origin(t.Annotated[str, 'id']) is t.Annotated)
