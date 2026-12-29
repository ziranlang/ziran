# Covers: stdlib.types.GetSetDescriptorType stdlib.types.MemberDescriptorType
from collections import defaultdict, deque
import types


for owner, field in ((deque, deque.maxlen),
                     (defaultdict, defaultdict.default_factory),
                     (types.CellType, types.CellType.cell_contents),
                     (types.FrameType, types.FrameType.f_lineno),
                     (types.FrameType, types.FrameType.f_trace),
                     (types.FrameType, types.FrameType.f_trace_lines),
                     (types.FrameType, types.FrameType.f_trace_opcodes)):
    print(type(field).__name__, repr(field), field.__name__, field.__qualname__)
    print(field.__objclass__ is owner, field.__get__(None, owner) is field)
    print(isinstance(field, types.GetSetDescriptorType),
          isinstance(field, types.MemberDescriptorType))
    try:
        field.__get__(0)
    except TypeError as error:
        print(str(error))

for cls in (types.GetSetDescriptorType, types.MemberDescriptorType):
    try:
        cls()
    except TypeError as error:
        print(str(error))

counts = defaultdict(list)
factory = defaultdict.default_factory
print(types.MemberDescriptorType.__get__(factory, counts) is list)
print(types.MemberDescriptorType.__set__(factory, counts, int), counts['key'])
print(types.MemberDescriptorType.__delete__(factory, counts), counts.default_factory)
cell = types.CellType(17)
contents = types.CellType.cell_contents
print(types.GetSetDescriptorType.__get__(contents, cell))
print(types.GetSetDescriptorType.__set__(contents, cell, 42), cell.cell_contents)
print(types.GetSetDescriptorType.__delete__(contents, cell))
try:
    print(cell.cell_contents)
except ValueError as error:
    print(str(error))

for kind, field in ((types.MemberDescriptorType, deque.maxlen),
                    (types.GetSetDescriptorType, factory)):
    try:
        kind.__get__(field, counts)
    except TypeError as error:
        print(str(error))
    for key in ('__name__', '__objclass__', '__qualname__'):
        try:
            setattr(field, key, None)
        except AttributeError as error:
            print(str(error))
    print(field.__name__, field.__qualname__)
