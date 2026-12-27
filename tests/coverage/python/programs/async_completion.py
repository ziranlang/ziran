# Covers: stdlib.asyncio.wait stdlib.asyncio.shield stdlib.asyncio.as_completed stdlib.asyncio.FIRST_COMPLETED stdlib.asyncio.FIRST_EXCEPTION stdlib.asyncio.ALL_COMPLETED
import asyncio


async def main():
    open_task = asyncio.Future()
    finished = asyncio.Future()
    finished.set_result(4)
    done, pending = await asyncio.wait([open_task, finished, finished], return_when=asyncio.FIRST_COMPLETED)
    print(done == {finished}, pending == {open_task}, finished.result())
    done, pending = await asyncio.wait([open_task], timeout=0)
    print(len(done), pending == {open_task}, open_task.cancelled())
    problem = asyncio.Future()
    problem.set_exception(ValueError('failed'))
    done, pending = await asyncio.wait([problem, open_task], return_when=asyncio.FIRST_EXCEPTION)
    print(done == {problem}, pending == {open_task}, str(problem.exception()))
    outer = asyncio.shield(open_task)
    print(outer is open_task, outer.cancel(), open_task.cancelled())
    open_task.set_result(7)
    print(await open_task, asyncio.shield(finished) is finished)
    done, pending = await asyncio.wait([open_task, finished], return_when=asyncio.ALL_COMPLETED)
    print(len(done), len(pending))
    one = asyncio.Future()
    two = asyncio.Future()
    completions = asyncio.as_completed([one, two, one])
    two.set_result('second')
    one.set_result('first')
    for completion in completions:
        print(await completion)
    later = asyncio.Future()
    sequence = asyncio.as_completed([later])
    later.set_result('next')
    async for task in sequence:
        print(task is later, task.result())
    protected = asyncio.Future()
    shielded = asyncio.shield(protected)
    protected.set_result(11)
    print(await shielded)
    unready = asyncio.Future()
    for completion in asyncio.as_completed([unready], timeout=0):
        try:
            await completion
        except TimeoutError:
            print('timeout', unready.done())
    unready.cancel()
    for tasks, mode in (([], asyncio.ALL_COMPLETED), ([one], 'wrong')):
        try:
            await asyncio.wait(tasks, return_when=mode)
        except ValueError as error:
            print(str(error))


asyncio.run(main())
