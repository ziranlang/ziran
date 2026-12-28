# Covers: stdlib.types.CoroutineType
# Reads: stdlib.types.CoroutineType.cr_origin stdlib.types.CoroutineType.cr_code
import asyncio
import sys
import types


async def twice(value):
    return value * 2


def create(value):
    return twice(value)


def sample(depth, extra=0):
    if extra:
        return sample(depth, extra - 1)
    sys.set_coroutine_origin_tracking_depth(depth)
    task = create(4)
    print(type(task) is types.CoroutineType, isinstance(task, types.CoroutineType))
    print(task.cr_code is twice.__code__, task.cr_code.co_name, task.cr_code.co_flags)
    origin = task.cr_origin
    if origin is None:
        print(origin)
    else:
        print(type(origin).__name__, [(path.endswith('coroutine_origin.py'), line, name) for path, line, name in origin])
    sys.set_coroutine_origin_tracking_depth(0)
    print(asyncio.run(task))
    print(task.cr_origin is origin, task.cr_code is twice.__code__)


async def recurse(count):
    if not count:
        return 0
    other = recurse(count - 1)
    print([(line, name) for path, line, name in other.cr_origin])
    return 1 + await other


initial = sys.get_coroutine_origin_tracking_depth()
try:
    for depth in (0, 1, 2, 3):
        sample(depth)
    # Keep all eight requested frames inside this program under instrumentation.
    sample(8, 5)
    sys.set_coroutine_origin_tracking_depth(1)
    work = recurse(3)
    print(asyncio.run(work))
    for key in ('cr_code', 'cr_origin'):
        for fn, args in ((setattr, (key, 2)), (delattr, (key,))):
            try:
                fn(work, *args)
            except AttributeError as error:
                print(str(error))
finally:
    sys.set_coroutine_origin_tracking_depth(initial)
