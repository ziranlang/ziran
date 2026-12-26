# Covers: builtin.BaseExceptionGroup builtin.ExceptionGroup
# Calls: builtin.BaseExceptionGroup.derive builtin.BaseExceptionGroup.split builtin.BaseExceptionGroup.subgroup builtin.ExceptionGroup.derive builtin.ExceptionGroup.split builtin.ExceptionGroup.subgroup

def show(group):
    if group is None:
        print(None)
        return
    print(type(group).__name__, group.message, [type(e).__name__ for e in group.exceptions])
    for e in group.exceptions:
        if isinstance(e, BaseExceptionGroup):
            show(e)


nested = ExceptionGroup('inner', [KeyError('field'), TypeError('other')])
for group in (BaseExceptionGroup('cancelled', [KeyboardInterrupt(), nested]),
              ExceptionGroup('invalid', [ValueError('missing'), nested])):
    show(group.derive([IndexError(0)]))
    show(group.subgroup(LookupError))
    yes, no = group.split((TypeError, ValueError))
    show(yes)
    show(no)
    print(group.subgroup(BaseException) is group, group.subgroup(OverflowError))
    show(group.subgroup(lambda e: isinstance(e, KeyError)))
group.add_note('check')
matched, rest = group.split(ValueError)
print(matched.__notes__, rest.__notes__, rest.__notes__ is group.__notes__)
for condition in (42, (ValueError, 42)):
    try:
        group.subgroup(condition)
    except TypeError as error:
        print(str(error))
for fn in (lambda: group.derive([]), lambda: group.derive([1]),
           lambda: ExceptionGroup('bad', [KeyboardInterrupt()]),
           lambda: group.derive(), lambda: group.split()):
    try:
        fn()
    except (TypeError, ValueError) as error:
        print(str(error))
for condition in (None, (), (TypeError, LookupError)):
    try:
        show(group.subgroup(condition))
    except TypeError as error:
        print(str(error))
seen = []


def test(error):
    seen.append(type(error).__name__)
    return isinstance(error, (TypeError, LookupError))


left, right = group.split(test)
show(left)
show(right)
print(seen)
