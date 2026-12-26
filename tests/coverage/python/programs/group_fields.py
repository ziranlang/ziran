# Covers: builtin.BaseExceptionGroup builtin.ExceptionGroup
# Reads: builtin.BaseExceptionGroup.exceptions builtin.BaseExceptionGroup.message builtin.ExceptionGroup.exceptions builtin.ExceptionGroup.message
for group in (BaseExceptionGroup('cancelled', [KeyboardInterrupt(), ValueError('bad')]),
              ExceptionGroup('invalid', [ValueError('missing'), KeyError('field')])):
    print(group.message, type(group.exceptions).__name__, str(group))
    for error in group.exceptions:
        print(type(error).__name__, str(error))
