# Covers: stdlib.weakref
import weakref


class Resource:
    pass


resource = Resource()
events = []


def release(name, *, reason):
    events.append((name, reason))
    return len(events)


cleanup = weakref.finalize(resource, release, 'file', reason='closed')
print(events, cleanup.alive, cleanup.atexit)
obj, func, args, kwargs = cleanup.peek()
print(obj is resource, func is release, args, kwargs)
cleanup.atexit = False
print(cleanup.alive, cleanup.atexit, cleanup(), cleanup(), events)
cleanup.atexit = True
print(cleanup.alive, cleanup.atexit, cleanup.peek(), cleanup.detach())

other = weakref.finalize(resource, events.append, 'detached')
obj, func, args, kwargs = other.detach()
print(obj is resource, args, kwargs, other.alive, other(), other.detach(), events)


def fail():
    print('during cleanup', failed.alive, failed.peek(), failed())
    raise ValueError('cleanup failed')


failed = weakref.finalize(resource, fail)
try:
    failed()
except ValueError as error:
    print(str(error), failed.alive, failed())


class Slotted:
    __slots__ = ()


class WeakResource(Slotted):
    __slots__ = ('__weakref__',)


for target in ([], 1, Slotted(), WeakResource()):
    try:
        handle = weakref.finalize(target, events.append, 'released')
    except TypeError as error:
        print(str(error))
    else:
        print(handle.peek()[0] is target, handle(), events)
