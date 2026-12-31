# Covers: stdlib.asyncio.SelectorEventLoop
# Calls: stdlib.asyncio.SelectorEventLoop.call_soon stdlib.asyncio.SelectorEventLoop.run_forever stdlib.asyncio.SelectorEventLoop.run_until_complete
import asyncio


def exercise(loop, error):
    seen = []

    def interrupt():
        seen.append('interrupt')
        loop.call_soon(seen.append, 'new')
        raise error('paused')

    def pending():
        seen.append('pending')
        loop.call_soon(seen.append, 'next')

    loop.call_soon(seen.append, 'first')
    loop.call_soon(interrupt)
    loop.call_soon(seen.append, 'cancelled').cancel()
    loop.call_soon(pending)
    loop.call_later(0, seen.append, 'timer')
    try:
        loop.run_forever()
    except (KeyboardInterrupt, SystemExit) as exc:
        print(type(exc).__name__, loop.is_running(), seen)
    for _ in range(2):
        loop.stop()
        loop.run_forever()
        print(seen)


async def interrupt_task(error):
    await asyncio.sleep(0)
    raise error('paused')


async def resume():
    await asyncio.sleep(0)
    return 'resumed'


loop = asyncio.SelectorEventLoop()
try:
    for error in (KeyboardInterrupt, SystemExit):
        exercise(loop, error)
        try:
            loop.run_until_complete(interrupt_task(error))
        except (KeyboardInterrupt, SystemExit) as exc:
            print(type(exc).__name__, str(exc), loop.is_running())
        print(loop.run_until_complete(resume()))
finally:
    loop.close()
