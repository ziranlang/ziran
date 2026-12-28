# Covers: stdlib.sys.addaudithook builtin.input
# Stdin: "one\ntwo\n"
import sys


frames = []


def observe(event, args):
    if event == 'sys._getframe':
        frames.append(args[0])
    elif event.startswith('builtins.input'):
        print(event, args)
        if args == ('blocked',):
            raise PermissionError('denied')


def probe():
    frame = sys._getframe()
    print(len(frames), frames[-1] is frame)
    try:
        sys._getframe(1000)
    except ValueError:
        print('no such frame', len(frames))


def generator():
    yield len(frames)


sys.addaudithook(observe)
print(next(generator()))
probe()
for name in ('stdin', 'stdout', 'stderr'):
    original = getattr(sys, name)
    try:
        setattr(sys, name, None)
        input('missing')
    except RuntimeError as exc:
        message = str(exc)
    finally:
        setattr(sys, name, original)
    print(message)
try:
    input('blocked')
except PermissionError as exc:
    print(str(exc))
print(input('text? '))
print(input())
