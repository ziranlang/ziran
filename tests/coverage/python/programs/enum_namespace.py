# Covers: stdlib.enum.EnumDict stdlib.enum.EnumDict.clear stdlib.enum.EnumDict.copy stdlib.enum.EnumDict.fromkeys stdlib.enum.EnumDict.get stdlib.enum.EnumDict.items stdlib.enum.EnumDict.keys stdlib.enum.EnumDict.member_names stdlib.enum.EnumDict.pop stdlib.enum.EnumDict.popitem stdlib.enum.EnumDict.setdefault stdlib.enum.EnumDict.update stdlib.enum.EnumDict.values
import enum as e


try:
    print(e.EnumDict.member_names)
except AttributeError as error:
    print(type(error).__name__, str(error))
namespace = e.EnumDict('Color')
namespace['__module__'] = 'palette'
namespace['_ignore_'] = 'helper'
namespace['helper'] = 'skip'
namespace['RED'] = 1
e.EnumDict.update(namespace, {'ROSE': 1, 'BLUE': 2})
namespace['note'] = e.nonmember('draft')
namespace['ignore_me'] = staticmethod(str)
print(namespace.member_names, namespace['note'], e.EnumDict.get(namespace, 'BLUE'))
print(list(e.EnumDict.keys(namespace))[:-1], list(e.EnumDict.values(namespace))[:-1], list(e.EnumDict.items(namespace))[:-1])
print(type(e.EnumDict.copy(namespace)).__name__, e.EnumDict.copy(namespace)['BLUE'])
try:
    namespace['RED'] = 3
except TypeError as error:
    print(type(error).__name__, str(error))
try:
    namespace['_invalid_'] = 1
except ValueError as error:
    print(type(error).__name__, str(error))
print(e.EnumDict.setdefault(namespace, 'other', 5), namespace.member_names)
print(e.EnumDict.popitem(namespace), e.EnumDict.pop(namespace, 'helper'), namespace.member_names)
names = e.EnumDict.fromkeys(('cat', 'dog'), 8)
print(type(names).__name__, names.member_names, list(names.items()))
print(e.EnumDict.clear(names), len(names), names.member_names)
