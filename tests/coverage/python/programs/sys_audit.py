# Covers: stdlib.sys.audit stdlib.sys.addaudithook
import sys
from sys import audit


def check(fn, *args, **kwargs):
    try:
        print(fn(*args, **kwargs))
    except (TypeError, KeyboardInterrupt, LookupError) as exc:
        print(type(exc).__name__, str(exc))


class Event(str):
    pass


class Listener:
    def __call__(self, event, args):
        if event.startswith('case.'):
            print('second', event, args, args is received[-1])
        return False


def first(event, args):
    if event == 'sys.addaudithook':
        print('registration', args, rejection)
        if rejection == 'error':
            raise ValueError('veto')
        if rejection == 'interrupt':
            raise KeyboardInterrupt('stop')
    elif event.startswith('case.'):
        print('first', type(event).__name__, event, type(args).__name__, args)
        if event == 'case.start':
            sys.addaudithook(Listener())
            audit('case.nested', 17)
        elif event == 'case.list':
            args[0].append(4)
        elif event == 'case.stop':
            raise LookupError('stopped')
        received.append(args)
    return 1


def rejected(event, args):
    if event.startswith('case.'):
        print('unexpected', event)


received = []
rejection = None
check(sys.audit)
check(sys.audit, 5)
check(sys.audit, 'case.bad', args=2)
check(sys.addaudithook)
check(sys.addaudithook, unknown=first)
check(sys.addaudithook, first, hook=first)
print(sys.addaudithook(hook=first))
for rejection in ('error', 'interrupt'):
    check(sys.addaudithook, rejected)
rejection = None
print(sys.audit('case.start', 'a', 1, None))
values = [3]
print(audit('case.list', values), values)
check(sys.audit, 'case.stop')
check(sys.audit, None)
check(sys.audit, 5)
print(sys.audit(Event('case.Δ\x00tail'), ('a', 4)))
