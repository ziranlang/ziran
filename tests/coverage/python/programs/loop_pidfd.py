# Covers: stdlib.asyncio.PidfdChildWatcher
# Calls: stdlib.os.posix_spawn stdlib.os.waitpid stdlib.asyncio.PidfdChildWatcher.add_child_handler stdlib.asyncio.PidfdChildWatcher.remove_child_handler
import asyncio
import os
import warnings

policy = asyncio.DefaultEventLoopPolicy()
loop = policy.new_event_loop()


async def watch(watcher):
    completed = loop.create_future()

    def exited(pid, code, marker):
        completed.set_result((pid == child, code, marker))

    with watcher as current:
        child = os.posix_spawn('/bin/false', ['false'], {})
        try:
            print(current is watcher, watcher.add_child_handler(child, exited, 'done'))
            print(await completed)
            print(watcher.remove_child_handler(child))
        finally:
            try:
                os.waitpid(child, 0)
            except ChildProcessError:
                print('reaped')


try:
    with warnings.catch_warnings():
        warnings.simplefilter('ignore', DeprecationWarning)
        watcher = asyncio.PidfdChildWatcher()
        loop.run_until_complete(watch(watcher))
        watcher.close()
finally:
    loop.close()
