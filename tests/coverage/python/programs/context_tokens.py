# Covers: stdlib.contextvars.ContextVar stdlib.contextvars.Token.MISSING
# Reads: stdlib.contextvars.ContextVar.name stdlib.contextvars.Token.var stdlib.contextvars.Token.old_value
import contextvars

key = contextvars.ContextVar('name', default=10)
first = key.set(None)
second = key.set('changed')
print(key.name, first.var is key, first.old_value is contextvars.Token.MISSING)
print(second.var is key, second.old_value, key.get())
key.reset(second)
print(key.get())
key.reset(first)
print(key.get())
