# Covers: stdlib.asyncio.SelectorEventLoop
# Calls: stdlib.asyncio.SelectorEventLoop.call_soon stdlib.asyncio.SelectorEventLoop.run_forever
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


loop = asyncio.SelectorEventLoop()
try:
    exercise(loop, KeyboardInterrupt)
    exercise(loop, SystemExit)
finally:
    loop.close()
