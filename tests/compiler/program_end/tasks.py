import asyncio


async def worker(name, times):
    for i in range(times):
        print(name, i)
        await asyncio.sleep(0)
    return name


async def outer(name):
    print("outer", name)
    result = await inner(name)
    print("outer again", name)
    return result


async def inner(name):
    await asyncio.sleep(0)
    print("inner", name)
    return name * 2


async def slow(name, seconds):
    try:
        await asyncio.sleep(seconds)
        print("slept", name)
        return name
    except asyncio.CancelledError as error:
        print(name, "cancelled", error.args)
        raise
    finally:
        print("finally", name)


async def bad(seconds=0):
    await asyncio.sleep(seconds)
    raise ValueError("bad")


async def order():
    print(await asyncio.gather(worker("a", 2), worker("b", 3)))
    print(await asyncio.gather(outer("x"), outer("y")))
    first = asyncio.create_task(worker("first", 1))
    second = asyncio.create_task(worker("second", 1), name="second")
    print("created", second.get_name(), first.done())
    first.add_done_callback(lambda task: print("callback", task.result()))
    print(await second, await first, first.done(), first.exception())
    print(await asyncio.sleep(0.001, "result"), await asyncio.sleep(0, result=2))


async def errors():
    try:
        await asyncio.gather(bad(), worker("other", 3))
    except ValueError as error:
        print("caught", error)
    print(await asyncio.gather(bad(0.001), slow("s", 0.002), return_exceptions=True))
    print(await asyncio.gather())
    task = asyncio.create_task(bad())
    try:
        task.result()
    except asyncio.InvalidStateError as error:
        print("early", error)
    try:
        await task
    except ValueError as error:
        print("caught", error, repr(task.exception()))
    try:
        asyncio.create_task(5)
    except TypeError:
        print("not a coroutine")


async def reason():
    task = asyncio.create_task(slow("reason", 3600))
    await asyncio.sleep(0)
    task.cancel("because")
    try:
        await task
    except Exception:
        print("not reached")
    except BaseException as error:
        print(type(error).__name__, error)
    group = asyncio.gather(slow("one", 3600), slow("two", 3600))
    await asyncio.sleep(0)
    print(group.cancel())
    try:
        await group
    except asyncio.CancelledError:
        print("group cancelled")


async def main():
    await order()
    await errors()
    await reason()
    asyncio.create_task(slow("left over", 3600))
    await asyncio.sleep(0)
    print("main ends")
    return "value"


print(asyncio.run(main()))
print("after")
