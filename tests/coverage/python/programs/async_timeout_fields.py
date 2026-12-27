# Covers: stdlib.asyncio.TimeoutError stdlib.asyncio.TimeoutError.errno stdlib.asyncio.TimeoutError.filename stdlib.asyncio.TimeoutError.filename2 stdlib.asyncio.TimeoutError.strerror stdlib.asyncio.TimeoutError.characters_written
import asyncio

error = asyncio.TimeoutError(110, 'elapsed', 'request', None, 'response')
print(asyncio.TimeoutError.errno.__get__(error), asyncio.TimeoutError.strerror.__get__(error))
print(asyncio.TimeoutError.filename.__get__(error), asyncio.TimeoutError.filename2.__get__(error))
try:
    print(asyncio.TimeoutError.characters_written.__get__(error))
except AttributeError as missing:
    print(type(missing).__name__)
error.characters_written = 23
print(asyncio.TimeoutError.characters_written.__get__(error), str(error))
