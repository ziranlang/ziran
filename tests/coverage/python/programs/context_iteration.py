# Covers: stdlib.contextvars.Context stdlib.contextvars.ContextVar
# Calls: stdlib.contextvars.Context.items stdlib.contextvars.Context.keys stdlib.contextvars.Context.values
import contextvars

ctx = contextvars.Context()
first = contextvars.ContextVar('first')
second = contextvars.ContextVar('second', default=9)
print(len(ctx), list(ctx.keys()), list(ctx.values()), list(ctx.items()))
ctx.run(first.set, 4)
keys = ctx.keys()
values = ctx.values()
pairs = ctx.items()
old = ctx.copy()
ctx.run(first.set, 5)
ctx.run(second.set, 6)
print(iter(keys) is keys, next(keys) is first, list(keys))
print(list(values), list(values), next(pairs) == (first, 4), list(pairs))
print(len(ctx), sorted(k.name for k in ctx), sorted(ctx.values()))
print(sorted((key.name, value) for key, value in ctx.items()))
print(list(old.keys()) == [first], list(old.values()))
old.run(first.set, 8)
print(old.get(first), ctx.get(first))
for method in (ctx.items, ctx.keys, ctx.values):
    try:
        method(0)
    except TypeError:
        print('unexpected argument')
    stream = method()
    print(type(stream).__name__, len(list(stream)))
    try:
        next(stream)
    except StopIteration as error:
        print(error.args, error.value)
