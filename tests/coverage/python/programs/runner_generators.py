# Covers: stdlib.asyncio.Runner stdlib.asyncio.SelectorEventLoop
# Calls: stdlib.asyncio.SelectorEventLoop.shutdown_asyncgens stdlib.asyncio.SelectorEventLoop.shutdown_default_executor
import asyncio


async def stream(label):
    try:
        yield label
        yield 'again'
    finally:
        await asyncio.sleep(0)
        seen.append(label)
        if label == 'fail':
            raise RuntimeError('cleanup')


async def begin():
    for gen in streams:
        print(await gen.__anext__())
    await streams[0].aclose()
    print(seen)


def report(owner, context):
    print(owner is loop, context['asyncgen'] is streams[2], str(context['exception']))


for manual in (False, True):
    seen = []
    streams = [stream(name) for name in ('early', 'late', 'fail')]
    loop = asyncio.SelectorEventLoop()
    with asyncio.Runner(loop_factory=lambda: loop) as runner:
        loop.set_exception_handler(report)
        runner.run(begin())
        if manual:
            runner.run(loop.shutdown_asyncgens())
            runner.run(loop.shutdown_default_executor())
            try:
                loop.run_in_executor(None, print)
            except RuntimeError as error:
                print(str(error))
    print(sorted(seen), loop.is_closed())
