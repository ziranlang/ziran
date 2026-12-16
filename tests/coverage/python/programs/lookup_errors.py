# Covers: builtin.KeyError
values = {}
for key in ('missing', "a'b", 0, None, (3, 'x')):
    try:
        print(values[key])
    except KeyError as exc:
        print(type(exc) is KeyError, exc.args, str(exc), repr(exc))
try:
    del values['gone']
except LookupError as exc:
    print(exc.args, str(exc), repr(exc))
for error in (KeyError(), KeyError('missing'), KeyError('a', 'b'), ValueError(None)):
    print(error.args, str(error), repr(error))
