# Covers: stdlib._asyncio stdlib.asyncio.current_task stdlib.asyncio.get_running_loop stdlib.asyncio.create_task stdlib.asyncio.run
import asyncio
import _asyncio


async def worker(parent, loop):
    print(_asyncio.current_task() is asyncio.current_task(),
          _asyncio.current_task() is not parent, _asyncio.get_running_loop() is loop)
    await asyncio.sleep(0)
    return _asyncio.current_task().get_name()


async def main():
    parent = _asyncio.current_task()
    loop = _asyncio.get_running_loop()
    print(loop is asyncio.get_running_loop(), parent is asyncio.current_task())
    print(await asyncio.create_task(worker(parent, loop), name='child'))
    print(_asyncio.current_task() is parent)


asyncio.run(main())
try:
    _asyncio.get_running_loop()
except RuntimeError as error:
    print(str(error))
