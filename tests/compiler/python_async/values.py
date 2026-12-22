"""What can be awaited, and what each other value raises."""
import asyncio


class Ready:
    def __init__(self, value):
        self.value = value

    def __await__(self):
        return self.value.__await__()


class Slow:
    def __await__(self):
        print("a")
        yield
        print("b")
        yield
        return "slow"


class Steps:
    def __await__(self):
        value = yield from asyncio.sleep(0, 6).__await__()
        return value + (yield from asyncio.create_task(give(1)))


class Thenable:
    def then(self, done, failed):
        done(5)


class Count:
    def __init__(self, n):
        self.n = n

    def __iter__(self):
        return self

    def __next__(self):
        if self.n == 0:
            raise StopIteration("end")
        self.n -= 1
        return self.n


def walk(x):
    result = yield from x
    yield result


class Empty:
    def __await__(self):
        return 5


class Fails:
    def __await__(self):
        yield
        raise ValueError("no")


async def check(name, make):
    try:
        print(name, "ok", await make())
    except Exception as error:
        print(name, type(error).__name__, error)


async def give(value=7):
    return value


async def other():
    print("other")


async def main():
    await check("coroutine", lambda: Ready(give()))
    await check("sleep", lambda: Ready(asyncio.sleep(0, 4)))
    await check("task", lambda: Ready(asyncio.create_task(give(5))))
    await check("steps", Steps)
    await check("none", lambda: None)
    await check("list", lambda: [1])
    await check("dict", lambda: {"a": 1})
    await check("thenable", Thenable)
    await check("function", lambda: give)
    await check("float", lambda: 1.5)
    await check("bool", lambda: True)
    await check("tuple", lambda: ())
    await check("bytes", lambda: b"x")
    task = asyncio.create_task(other())
    await check("slow", Slow)
    await task
    await check("empty", Empty)
    await check("fails", Fails)
    inner = await give(asyncio.create_task(give(3)))
    print(inner is not None, await inner)
    used = give()
    await used
    await check("twice", lambda: used)
    for value in ([1, 2], "ab", {"k": 1}, Count(2), walk((3,))):
        print(list(walk(value)))
    print(await asyncio.gather(Slow(), give(1)))
    print(await asyncio.wait_for(give(2), 1))


asyncio.run(main())
