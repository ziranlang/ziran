# Covers: stdlib.types.FrameType stdlib.types.CodeType
# Reads: stdlib.types.FrameType.f_back stdlib.types.FrameType.f_code stdlib.types.FrameType.f_lineno stdlib.types.CodeType.co_filename stdlib.types.CodeType.co_firstlineno stdlib.types.CodeType.co_name stdlib.types.TracebackType.tb_frame stdlib.types.TracebackType.tb_lasti stdlib.types.TracebackType.tb_lineno stdlib.types.TracebackType.tb_next
import sys
import types


def inner():
    current = sys._getframe()
    caller = current.f_back
    code = current.f_code
    print(isinstance(current, types.FrameType), isinstance(code, types.CodeType))
    print(code.co_name, code.co_firstlineno, code.co_filename.endswith('frame_fields.py'))
    print(caller.f_code.co_name, current.f_lineno, caller.f_lineno)
    print(current.f_lineno, caller.f_lineno)
    raise ValueError('stopped')


def caller():
    try:
        inner()
    except ValueError as error:
        outer = error.__traceback__
        caught = outer.tb_next
        print(outer.tb_lineno, caught.tb_lineno, caught.tb_next)
        origin = caught.tb_frame
        print(origin.f_code.co_name, origin.f_lineno)
        explicit = types.TracebackType(caught, origin, 12, 27)
        print(explicit.tb_frame is origin, explicit.tb_next is caught,
              explicit.tb_lasti, explicit.tb_lineno)


caller()
