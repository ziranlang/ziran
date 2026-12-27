# Covers: stdlib.asyncio.CancelledError stdlib.asyncio.CancelledError.add_note stdlib.asyncio.CancelledError.args stdlib.asyncio.CancelledError.with_traceback stdlib.asyncio.InvalidStateError stdlib.asyncio.InvalidStateError.add_note stdlib.asyncio.InvalidStateError.args stdlib.asyncio.InvalidStateError.with_traceback stdlib.asyncio.TimeoutError stdlib.asyncio.TimeoutError.add_note stdlib.asyncio.TimeoutError.args stdlib.asyncio.TimeoutError.with_traceback
import asyncio


def check(error, arguments, add_note, with_traceback):
    print(type(error).__name__, arguments.__get__(error))
    print(add_note(error, 'source'), add_note(error, 'context'), error.__notes__)
    try:
        raise error
    except BaseException as caught:
        print(caught is error, with_traceback(caught, None) is error, caught.__traceback__)


check(asyncio.CancelledError('failure'), asyncio.CancelledError.args,
      asyncio.CancelledError.add_note, asyncio.CancelledError.with_traceback)
check(asyncio.InvalidStateError('failure'), asyncio.InvalidStateError.args,
      asyncio.InvalidStateError.add_note, asyncio.InvalidStateError.with_traceback)
check(asyncio.TimeoutError('failure'), asyncio.TimeoutError.args,
      asyncio.TimeoutError.add_note, asyncio.TimeoutError.with_traceback)
