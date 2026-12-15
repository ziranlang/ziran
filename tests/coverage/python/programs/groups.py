# Covers: TryStar builtin.ExceptionGroup builtin.ValueError builtin.TypeError
try:
    raise ExceptionGroup('batch', [ValueError('a'), TypeError('b'), ValueError('c')])
except* ValueError as errors:
    print(len(errors.exceptions))
except* TypeError as errors:
    print(str(errors.exceptions[0]))
