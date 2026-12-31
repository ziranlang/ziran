# Covers: stdlib.asyncio.DefaultEventLoopPolicy stdlib.asyncio.PidfdChildWatcher stdlib.asyncio.get_child_watcher stdlib.asyncio.set_child_watcher
# Calls: stdlib.asyncio.PidfdChildWatcher.add_child_handler stdlib.asyncio.PidfdChildWatcher.remove_child_handler stdlib.asyncio.PidfdChildWatcher.attach_loop stdlib.asyncio.PidfdChildWatcher.is_active stdlib.asyncio.PidfdChildWatcher.close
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
        asyncio.set_event_loop_policy(policy)
        watcher = asyncio.get_child_watcher()
        print(type(watcher).__name__, watcher is policy.get_child_watcher())
        print(watcher.is_active(), watcher.attach_loop(loop))
        loop.run_until_complete(watch(watcher))
        print(watcher.close(), watcher.is_active())
        explicit = asyncio.PidfdChildWatcher()
        asyncio.set_child_watcher(explicit)
        print(policy.get_child_watcher() is explicit)
        policy.set_child_watcher(None)
        print(policy.get_child_watcher() is watcher)
finally:
    asyncio.set_event_loop_policy(None)
    loop.close()
