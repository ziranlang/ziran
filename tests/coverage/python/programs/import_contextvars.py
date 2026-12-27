# Covers: stdlib.contextvars stdlib._contextvars stdlib.contextvars.Token stdlib.contextvars.Token.MISSING
# Calls: stdlib.contextvars.Context stdlib.contextvars.ContextVar
from contextvars import Context, ContextVar, Token
from _contextvars import copy_context

colour = ContextVar('colour', default='unset')
print(colour.name, colour.get(), colour.get('explicit'))
token = colour.set('red')
print(token.var is colour, token.old_value is Token.MISSING)
ctx = copy_context()

def replace(new):
    old = colour.set(new)
    return old.old_value, colour.get()

print(ctx.run(replace, 'blue'), colour.get(), ctx[colour])
print(ctx.copy().run(colour.get), Context().run(colour.get))
try:
    ctx.run(colour.reset, token)
except ValueError:
    print('wrong context', ctx.run(colour.get))
colour.reset(token)
print(colour.get())
try:
    colour.reset(token)
except RuntimeError:
    print('used')
