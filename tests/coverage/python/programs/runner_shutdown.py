# Covers: stdlib.asyncio.Runner
# Calls: stdlib.asyncio.Runner.close stdlib.asyncio.Runner.run stdlib.asyncio.Runner.get_loop
import asyncio


async def cleanup(mode):
    try:
        await asyncio.sleep(60)
    except asyncio.CancelledError:
        await asyncio.sleep(0)
        if mode == 'fail':
            raise RuntimeError('from cleanup')
        if mode == 'return':
            return 23
        raise


async def main():
    jobs = [asyncio.create_task(cleanup(mode)) for mode in ('return', 'cancel', 'fail')]
    await asyncio.sleep(0)
    return jobs


def report(owner, context):
    print(owner is loop, context['message'], str(context['exception']), context['task'] is failed)


async def invalid():
    coro = asyncio.sleep(0)
    try:
        runner.run(coro)
    except RuntimeError as error:
        print(str(error))
    finally:
        coro.close()
    raise KeyError('test')


runner = asyncio.Runner()
loop = runner.get_loop()
loop.set_exception_handler(report)
try:
    runner.run(invalid())
except KeyError as error:
    print(str(error), loop.is_running(), loop.is_closed())
finished, cancelled, failed = runner.run(main())
runner.close()
print(finished.result(), cancelled.cancelled(), type(failed.exception()).__name__)
print(loop.is_closed())
try:
    asyncio.get_event_loop()
except RuntimeError as error:
    print(str(error))
