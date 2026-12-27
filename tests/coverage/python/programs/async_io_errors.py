# Covers: stdlib.asyncio.IncompleteReadError stdlib.asyncio.LimitOverrunError stdlib.asyncio.SendfileNotAvailableError stdlib.asyncio.BrokenBarrierError
# Reads: stdlib.asyncio.IncompleteReadError.args stdlib.asyncio.LimitOverrunError.args stdlib.asyncio.SendfileNotAvailableError.args stdlib.asyncio.BrokenBarrierError.args
import asyncio

for expected in (None, 8):
    short = asyncio.IncompleteReadError(b'ab', expected)
    print(short.partial, short.expected, short.args, isinstance(short, EOFError))
limit = asyncio.LimitOverrunError('too long', 35)
print(limit.consumed, str(limit), limit.args)
for error in (short, limit):
    cls, args = error.__reduce__()
    rebuilt = cls(*args)
    print(type(rebuilt) is type(error), rebuilt.args == error.args)
for error in (asyncio.SendfileNotAvailableError('file'), asyncio.BrokenBarrierError('broken')):
    print(error.args, isinstance(error, RuntimeError))
