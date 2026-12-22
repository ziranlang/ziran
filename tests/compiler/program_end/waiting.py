import asyncio

log = []


async def locks():
    lock = asyncio.Lock()

    async def worker(name, delay):
        async with lock:
            log.append(name)
            await asyncio.sleep(delay)
            log.append(name.upper())

    await asyncio.gather(worker("a", 0.01), worker("b", 0), worker("c", 0))
    print("".join(log), lock.locked())
    try:
        lock.release()
    except RuntimeError as error:
        print("release:", error)
    await lock.acquire()
    waiting = [asyncio.create_task(lock.acquire(), name=f"w{i}") for i in range(3)]
    await asyncio.sleep(0)
    waiting[0].cancel()
    lock.release()
    print(await asyncio.gather(*waiting[:2], return_exceptions=True), waiting[2].done())
    waiting[2].cancel()


async def events():
    event = asyncio.Event()
    seen = []

    async def wait(name):
        seen.append((name, await event.wait()))

    tasks = [asyncio.create_task(wait(i)) for i in range(3)]
    await asyncio.sleep(0)
    print(event.is_set(), seen)
    event.set()
    event.clear()
    await asyncio.gather(*tasks)
    print(event.is_set(), seen)
    event.set()
    print(await event.wait())


async def queues():
    queue = asyncio.Queue(maxsize=2)
    order = []

    async def produce():
        for i in range(5):
            await queue.put(i)
            order.append(f"+{i}")

    async def consume():
        while True:
            item = await queue.get()
            order.append(f"-{item}")
            await asyncio.sleep(0)
            queue.task_done()

    consumers = [asyncio.create_task(consume()) for _ in range(2)]
    await produce()
    await queue.join()
    print(" ".join(order), queue.empty(), queue.qsize(), queue.maxsize)
    for consumer in consumers:
        consumer.cancel()
    print(await asyncio.gather(*consumers, return_exceptions=True))
    for call in (queue.get_nowait, queue.task_done):
        try:
            call()
        except (asyncio.QueueEmpty, ValueError) as error:
            print(type(error).__name__, error)
    queue.put_nowait(1)
    queue.put_nowait(2)
    try:
        queue.put_nowait(3)
    except asyncio.QueueFull as error:
        print(type(error).__name__, queue.full())
    getter = asyncio.create_task(asyncio.Queue().get())
    await asyncio.sleep(0)
    getter.cancel()
    try:
        await getter
    except asyncio.CancelledError:
        print("getter cancelled")


async def slow(result, delay=5):
    try:
        await asyncio.sleep(delay)
        return result
    except asyncio.CancelledError:
        print("slow cancelled", result)
        raise


async def timeouts():
    print(await asyncio.wait_for(slow("quick", 0), 1))
    print(await asyncio.wait_for(slow("no limit", 0), None))
    for limit in (0.01, 0, -1):
        try:
            await asyncio.wait_for(slow(limit), limit)
        except TimeoutError as error:
            print("timeout", limit, type(error.__cause__).__name__)
    done = asyncio.create_task(slow("done", 0))
    await done
    print(await asyncio.wait_for(done, 0))
    try:
        async with asyncio.timeout(0.01) as limit:
            await slow("block")
    except TimeoutError:
        print("block", limit.expired())
    async with asyncio.timeout(10) as limit:
        limit.reschedule(None)
        await asyncio.sleep(0)
    print(limit.expired(), limit.when())
    try:
        async with asyncio.timeout(5) as limit:
            raise KeyError("own")
    except KeyError as error:
        print(error, limit.expired())
    for again in (lambda: limit.reschedule(1), lambda: asyncio.timeout(1).reschedule(1)):
        try:
            again()
        except RuntimeError as error:
            print(error)
    try:
        async with asyncio.timeout(0.02):
            try:
                async with asyncio.timeout(0.01):
                    await slow("inner")
            except TimeoutError:
                print("inner timeout")
            await slow("outer")
    except TimeoutError:
        print("outer timeout")

    async def limited():
        async with asyncio.timeout(5):
            await slow("limited")

    task = asyncio.create_task(limited())
    await asyncio.sleep(0)
    task.cancel()
    try:
        await task
    except asyncio.CancelledError:
        print("cancelled, not a timeout", task.cancelling())


async def fail(error, delay=0):
    await asyncio.sleep(delay)
    raise error


async def groups():
    async with asyncio.TaskGroup() as group:
        first = group.create_task(slow("one", 0.01), name="first")
        second = group.create_task(slow("two", 0))
        print(group)
    print(first.result(), second.result(), first.get_name(), group)
    try:
        async with asyncio.TaskGroup() as group:
            group.create_task(slow("sibling"))
            group.create_task(fail(ValueError("bad")))
            await slow("body")
    except* ValueError as errors:
        print(repr(errors), errors.exceptions)
    try:
        async with asyncio.TaskGroup() as group:
            group.create_task(slow("child"))
            await asyncio.sleep(0)
            raise KeyError("body")
    except ExceptionGroup as errors:
        print(errors, errors.exceptions)
    for other in (group, asyncio.TaskGroup()):
        try:
            other.create_task(slow("late"))
        except RuntimeError as error:
            print(error)

    async def outer():
        async with asyncio.TaskGroup() as inside:
            inside.create_task(slow("inside"))

    task = asyncio.create_task(outer())
    await asyncio.sleep(0)
    await asyncio.sleep(0)
    task.cancel()
    print(await asyncio.gather(task, return_exceptions=True), task.cancelled())
    try:
        async with asyncio.timeout(0.01):
            async with asyncio.TaskGroup() as group:
                group.create_task(slow("limited group"))
    except TimeoutError:
        print("group timeout")


async def main():
    for name, part in (("locks", locks), ("events", events), ("queues", queues),
                       ("timeouts", timeouts), ("groups", groups)):
        print(f"-- {name}")
        await part()


asyncio.run(main())
