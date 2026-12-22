"""Promises of another language in every place where asyncio takes a coroutine."""
import asyncio
import package as m


def attempt(coroutine):
    try:
        return asyncio.run(coroutine)
    except Exception as error:
        return 'failed ' + str(error)


async def waits():
    try:
        await m.never()
    except asyncio.CancelledError as error:
        print('stopped', error)
        raise


async def timeout(coroutine):
    try:
        await asyncio.wait_for(coroutine, 0.02)
    except asyncio.TimeoutError:
        print('timeout')


async def main():
    print(await m.slow(1), (await m.later(2)).x)
    for make in (m.bad, m.slowBad):
        try:
            await make(3)
        except Exception as error:
            print('caught', error)
    print(await asyncio.gather(m.slow(4), m.slow(5)))
    results = await asyncio.gather(m.slow(6), m.slowBad(7), return_exceptions=True)
    print(results[0], results[1])
    task = asyncio.create_task(m.slow(8))
    print(await task, task.done(), await asyncio.wait_for(m.slow(9), 1))
    await timeout(m.never())
    await timeout(waits())
    task = asyncio.create_task(waits())
    await asyncio.sleep(0)
    task.cancel('why')
    try:
        await task
    except asyncio.CancelledError:
        print('cancelled', task.cancelled())
    return 'end'


print(attempt(m.slow(1)), attempt(m.bad(2)), attempt(m.slowBad(3)))
print(asyncio.run(main()))
