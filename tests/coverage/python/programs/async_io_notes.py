# Covers: stdlib.asyncio.IncompleteReadError stdlib.asyncio.LimitOverrunError stdlib.asyncio.SendfileNotAvailableError stdlib.asyncio.BrokenBarrierError
# Calls: stdlib.asyncio.IncompleteReadError.add_note stdlib.asyncio.IncompleteReadError.with_traceback stdlib.asyncio.LimitOverrunError.add_note stdlib.asyncio.LimitOverrunError.with_traceback stdlib.asyncio.SendfileNotAvailableError.add_note stdlib.asyncio.SendfileNotAvailableError.with_traceback stdlib.asyncio.BrokenBarrierError.add_note stdlib.asyncio.BrokenBarrierError.with_traceback
import asyncio

for error in (asyncio.IncompleteReadError(b'ab', 4), asyncio.LimitOverrunError('long', 4),
              asyncio.SendfileNotAvailableError('file'), asyncio.BrokenBarrierError('broken')):
    try:
        raise error
    except Exception as caught:
        print(type(caught).__name__, caught.add_note('operation failed'), caught.__notes__)
        print(caught.with_traceback(None) is caught, caught.__traceback__ is None)
