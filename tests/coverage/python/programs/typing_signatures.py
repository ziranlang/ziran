# Covers: stdlib.typing.Concatenate stdlib.typing.LiteralString stdlib.typing.Never stdlib.typing.NoReturn stdlib.typing.ReadOnly stdlib.typing.Self stdlib.typing.TypeAlias stdlib.typing.TypeGuard stdlib.typing.TypeIs stdlib.typing.Unpack
# Reads: stdlib.typing.ParamSpec.args stdlib.typing.ParamSpec.kwargs
import typing as t

p = t.ParamSpec('P')
print(p.args, p.kwargs, t.get_origin(p.args) is p, t.get_origin(p.kwargs) is p)
sig = t.Callable[t.Concatenate[str, p], int]
print(sig, t.get_args(sig), t.get_args(t.get_args(sig)[0]))
ts = t.TypeVarTuple('Ts')
print(t.Unpack[ts], t.get_args(t.Unpack[ts]))
for special in (t.ReadOnly[int], t.TypeGuard[str], t.TypeIs[bytes]):
    print(special, t.get_args(special))
for special in (t.LiteralString, t.Never, t.NoReturn, t.Self, t.TypeAlias):
    print(special, t.get_origin(special), t.get_args(special))
