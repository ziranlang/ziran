# Covers: stdlib.types.GeneratorType stdlib.types.FrameType
# Reads: stdlib.types.GeneratorType.gi_frame stdlib.types.FrameType.f_code stdlib.types.FrameType.f_lineno stdlib.types.FrameType.f_back
import sys
import types


def counter(start):
    print(sys._getframe() is g.gi_frame, g.gi_frame.f_back.f_code.co_name)
    yield start
    yield start + 1
    yield from [start + 2, start + 3]


def show(g, frame):
    print(type(g) is types.GeneratorType, g.gi_frame is frame, g.gi_frame is None)
    if g.gi_frame is not None:
        f = g.gi_frame
        print(type(f) is types.FrameType, f.f_code is g.gi_code, f.f_lineno, f.f_back is None)
        print(f.f_code.co_name, f.f_code.co_firstlineno, f.f_code.co_varnames)


g = counter(3)
frame = g.gi_frame
show(g, frame)
for value in g:
    print(value)
    show(g, frame)
show(g, frame)
a, b = (i + 1 for i in range(3)), (j * 3 for j in [2, 4])
for it in (a, b):
    frame = it.gi_frame
    show(it, frame)
    print(next(it))
    show(it, frame)
    it.close()
    show(it, frame)


def stream():
    print(sys._getframe() is child.gi_frame, child.gi_frame.f_lineno)
    print(child.gi_frame.f_back is outer.gi_frame, sys._getframe(1) is outer.gi_frame)
    yield
    answer = yield 3
    return answer


def delegate():
    value = yield from child
    yield value


child = stream()
outer = delegate()
print(next(outer), child.gi_frame.f_lineno, outer.gi_frame.f_lineno)
print(child.gi_frame.f_back, outer.gi_frame.f_back)
print(next(outer), child.gi_frame.f_lineno)
print(outer.send(5), child.gi_frame, outer.gi_frame.f_lineno)
outer.close()
print(outer.gi_frame)
