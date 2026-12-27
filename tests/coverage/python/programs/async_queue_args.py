# Covers: stdlib.asyncio.QueueEmpty stdlib.asyncio.QueueFull stdlib.asyncio.QueueShutDown
# Reads: stdlib.asyncio.QueueEmpty.args stdlib.asyncio.QueueFull.args stdlib.asyncio.QueueShutDown.args
import asyncio

for error in (asyncio.QueueEmpty('get'), asyncio.QueueFull('put', 2), asyncio.QueueShutDown()):
    print(error.args)
    error.args = ('closed',)
    print(error.args, str(error))
