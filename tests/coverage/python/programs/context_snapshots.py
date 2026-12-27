# Covers: stdlib.contextvars.ContextVar stdlib.contextvars.Context
# Calls: stdlib.contextvars.copy_context stdlib.contextvars.Context.copy stdlib.contextvars.Context.get stdlib.contextvars.Context.run stdlib.contextvars.ContextVar.get stdlib.contextvars.ContextVar.set stdlib.contextvars.ContextVar.reset
import contextvars

key = contextvars.ContextVar('label', default='none')
empty = contextvars.Context()
print(empty.get(key), empty.get(key, 'absent'), key.get())
first = key.set('root')
saved = contextvars.copy_context()
other = saved.copy()


def update(name):
    previous = key.get()
    key.set(name)
    return previous, key.get()


print(saved.run(update, 'saved'), other.run(update, 'other'))
print(saved.get(key), other.get(key), key.get())
try:
    saved.run(saved.run, update, 'invalid')
except RuntimeError:
    print('recursive entry refused', saved.run(key.get))
key.reset(first)
print(key.get(), saved.get(key))
