# Covers: TryStar
try:
    raise ExceptionGroup('batch', [ValueError('a'), TypeError('b'), ValueError('c')])
except* ValueError as errors:
    print(len(errors.exceptions))
except* TypeError as errors:
    print(str(errors.exceptions[0]))
