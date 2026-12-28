# Covers: stdlib.sys.set_coroutine_origin_tracking_depth stdlib.sys.get_coroutine_origin_tracking_depth
import sys


class Depth:
    def __index__(self):
        return 3


get = sys.get_coroutine_origin_tracking_depth
set_depth = sys.set_coroutine_origin_tracking_depth
initial = get()
print(initial)
try:
    for n in (1, True, 0, Depth(), None, -1, 0.0, 1.5, '3', 2**40, -2**40, 2**100):
        try:
            print(set_depth(n), get())
        except Exception as error:
            print(type(error).__name__, str(error), get())
    for fn, args, kwargs in ((get, (1,), {}), (get, (), {'depth': 2}),
                             (set_depth, (), {}), (set_depth, (0, 1), {}),
                             (set_depth, (), {'depth': 2}), (set_depth, (), {'invalid': 2})):
        try:
            print(fn(*args, **kwargs), get())
        except Exception as error:
            print(type(error).__name__, str(error), get())
finally:
    sys.set_coroutine_origin_tracking_depth(initial)
print(sys.get_coroutine_origin_tracking_depth())
