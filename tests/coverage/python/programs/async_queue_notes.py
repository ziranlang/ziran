# Covers: stdlib.asyncio.Queue stdlib.asyncio.QueueEmpty stdlib.asyncio.QueueFull stdlib.asyncio.QueueShutDown
# Calls: stdlib.asyncio.QueueEmpty.add_note stdlib.asyncio.QueueEmpty.with_traceback stdlib.asyncio.QueueFull.add_note stdlib.asyncio.QueueFull.with_traceback stdlib.asyncio.QueueShutDown.add_note stdlib.asyncio.QueueShutDown.with_traceback
import asyncio

queue = asyncio.Queue(1)
for step in range(3):
    try:
        if step == 0:
            queue.get_nowait()
        elif step == 1:
            queue.put_nowait(1)
            queue.put_nowait(2)
        else:
            queue.shutdown(immediate=True)
            queue.get_nowait()
    except (asyncio.QueueEmpty, asyncio.QueueFull, asyncio.QueueShutDown) as error:
        print(type(error).__name__, error.add_note(f'operation {step}'), error.__notes__)
        print(error.__traceback__ is not None, error.with_traceback(None) is error, error.__traceback__)
