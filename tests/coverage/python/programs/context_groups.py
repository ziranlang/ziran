# Covers: stdlib.contextlib builtin.ExceptionGroup
from contextlib import suppress


with suppress(ValueError):
    raise ExceptionGroup('all', [ValueError('handled')])
try:
    with suppress(LookupError):
        raise ExceptionGroup('batch', [IndexError('a'), TypeError('b'),
                                      ExceptionGroup('inner', [KeyError('c'), ValueError('d')])])
except ExceptionGroup as group:
    print(group.message, len(group.exceptions))
    for item in group.exceptions:
        if isinstance(item, ExceptionGroup):
            print(item.message, len(item.exceptions), str(item.exceptions[0]))
        else:
            print(str(item))
