# Covers: stdlib.types.FrameType
# Reads: stdlib.types.FrameType.f_trace stdlib.types.FrameType.f_trace_lines stdlib.types.FrameType.f_trace_opcodes
import sys
import types


def events():
    yield sys._getframe()
    yield sys._getframe()


def trace(frame, event, arg):
    return trace


def show(frame):
    print(isinstance(frame, types.FrameType), frame.f_trace is None,
          frame.f_trace is trace, frame.f_trace_lines, frame.f_trace_opcodes)


left, right = events(), events()
frame = left.gi_frame
show(frame)
frame.f_trace = trace
frame.f_trace_lines = False
frame.f_trace_opcodes = True
show(next(left))
show(next(right))
for key in ('f_trace_lines', 'f_trace_opcodes'):
    for value in (1, 0, None, 'yes'):
        try:
            setattr(frame, key, value)
        except TypeError as exc:
            print(key, str(exc))
show(frame)
del frame.f_trace
show(next(left))
frame.f_trace = trace
frame.f_trace = None
frame.f_trace_lines = True
frame.f_trace_opcodes = False
show(frame)
left.close()
right.close()
show(frame)
