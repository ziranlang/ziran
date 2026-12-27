# Covers: stdlib._typing stdlib.typing stdlib.typing.NoDefault stdlib.typing.ParamSpec stdlib.typing.ParamSpecArgs stdlib.typing.ParamSpecKwargs stdlib.typing.TypeVarTuple
# Calls: stdlib.typing.ParamSpec.has_default stdlib.typing.TypeVar.has_default stdlib.typing.TypeVarTuple.has_default
import _typing
import typing

for cls in (typing.TypeVar, typing.ParamSpec, typing.TypeVarTuple):
    print(getattr(_typing, cls.__name__) is cls)
    a = cls('T')
    b = cls('U', default=int)
    print(a, a.__default__ is typing.NoDefault, a.has_default(), b.__default__, b.has_default())
print(_typing.NoDefault is typing.NoDefault, _typing._idfunc('value'))
p = _typing.ParamSpec('P', bound=str, contravariant=True)
print(p.__name__, p.__bound__, p.__contravariant__, p.args, p.kwargs)
print(type(p.args) is typing.ParamSpecArgs, type(p.kwargs) is typing.ParamSpecKwargs)
print(typing.get_origin(p.args) is p, typing.get_origin(p.kwargs) is p)
