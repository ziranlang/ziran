# Covers: stdlib.contextlib.redirect_stderr stdlib.contextlib.redirect_stdout stdlib.io.StringIO
import contextlib
import io
import sys

original = sys.stderr
errors = io.StringIO()
output = io.StringIO()
redirect = contextlib.redirect_stderr(new_target=errors)
try:
    with redirect as target:
        print(target is errors, target is sys.stderr, file=sys.stderr)
        with redirect, contextlib.redirect_stdout(output):
            print('out')
            print('nested', file=sys.stderr)
        print(sys.stderr.write('after\n'))
        raise ValueError('exit')
except ValueError as exc:
    print(str(exc), original is sys.stderr)
print(repr(errors.getvalue()), repr(output.getvalue()))
print('restored', file=sys.stderr)
