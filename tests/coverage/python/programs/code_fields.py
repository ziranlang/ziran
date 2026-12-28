# Covers: stdlib.types.CodeType
# Reads: stdlib.types.CodeType.co_argcount stdlib.types.CodeType.co_cellvars stdlib.types.CodeType.co_code stdlib.types.CodeType.co_consts stdlib.types.CodeType.co_exceptiontable stdlib.types.CodeType.co_filename stdlib.types.CodeType.co_firstlineno stdlib.types.CodeType.co_flags stdlib.types.CodeType.co_freevars stdlib.types.CodeType.co_kwonlyargcount stdlib.types.CodeType.co_linetable stdlib.types.CodeType.co_lnotab stdlib.types.CodeType.co_name stdlib.types.CodeType.co_names stdlib.types.CodeType.co_nlocals stdlib.types.CodeType.co_posonlyargcount stdlib.types.CodeType.co_qualname stdlib.types.CodeType.co_stacksize stdlib.types.CodeType.co_varnames
import sys
import types
import warnings


def outer(left, /, right=3, *items, label, active=True, **keys):
    limit = len(items)
    def inner(x):
        try:
            return left + right + x // limit
        except ZeroDivisionError:
            return -1
    print(sys._getframe().f_code is outer.__code__)
    return inner


def show(code):
    print(type(code) is types.CodeType, code.co_name, code.co_qualname,
          code.co_firstlineno, code.co_filename.endswith('code_fields.py'))
    print(code.co_argcount, code.co_posonlyargcount, code.co_kwonlyargcount,
          code.co_nlocals, code.co_stacksize, code.co_flags)
    print(code.co_varnames, code.co_cellvars, code.co_freevars, code.co_names)
    print([(c.co_name if isinstance(c, types.CodeType) else c) for c in code.co_consts])
    print(code.co_code.hex(), code.co_exceptiontable.hex(), code.co_linetable.hex())
    with warnings.catch_warnings():
        warnings.simplefilter('ignore', DeprecationWarning)
        print(code.co_lnotab.hex())


fn = outer(7, label='sample')
other = outer(4, 5, 6, label='other')
print(fn(5), other(6), fn.__code__ is other.__code__)
print(fn.__code__ is outer.__code__.co_consts[1])
show(outer.__code__)
show(fn.__code__)
