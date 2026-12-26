# Covers: stdlib.contextlib With
# Calls: stdlib.contextlib.ExitStack stdlib.contextlib.ExitStack.callback stdlib.contextlib.ExitStack.close stdlib.contextlib.ExitStack.enter_context stdlib.contextlib.ExitStack.pop_all stdlib.contextlib.closing
from contextlib import closing, nullcontext, suppress, ExitStack


class Resource:
    def __init__(self, name):
        self.name = name

    def close(self):
        print('close', self.name)


with nullcontext(7) as value, closing(Resource('a')) as r:
    print(value, r.name)
with suppress(LookupError):
    raise KeyError('missing')
try:
    with suppress(ValueError):
        raise IndexError('index')
except IndexError as error:
    print(str(error))
with ExitStack() as stack:
    stack.callback(print, 'last')
    stack.enter_context(closing(Resource('b')))
    keep = stack.pop_all()
    stack.callback(print, 'first')
    stack.enter_context(suppress(ValueError))
    raise ValueError('handled')
print('outside')
keep.close()
keep.close()
