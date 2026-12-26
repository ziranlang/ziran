# Covers: stdlib.types
# Calls: stdlib.types.EllipsisType stdlib.types.NoneType stdlib.types.NotImplementedType
from types import GenericAlias, UnionType, NoneType, EllipsisType, NotImplementedType

print(type(list[int]) is GenericAlias, type(str | int) is UnionType)
print(GenericAlias(list, int) == list[int], GenericAlias(dict, (str, int)))
print(isinstance(None, NoneType), type(...) is EllipsisType, type(NotImplemented) is NotImplementedType)
print(NoneType() is None, EllipsisType() is ..., NotImplementedType() is NotImplemented)
