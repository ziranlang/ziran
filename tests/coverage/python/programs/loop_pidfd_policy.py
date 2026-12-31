# Covers: stdlib.asyncio.DefaultEventLoopPolicy stdlib.asyncio.PidfdChildWatcher stdlib.asyncio.get_child_watcher stdlib.asyncio.set_child_watcher
# Calls: stdlib.asyncio.PidfdChildWatcher.remove_child_handler stdlib.asyncio.PidfdChildWatcher.attach_loop stdlib.asyncio.PidfdChildWatcher.is_active stdlib.asyncio.PidfdChildWatcher.close
import asyncio
import warnings

policy = asyncio.DefaultEventLoopPolicy()
loop = policy.new_event_loop()

try:
    with warnings.catch_warnings():
        warnings.simplefilter('ignore', DeprecationWarning)
        asyncio.set_event_loop_policy(policy)
        watcher = asyncio.get_child_watcher()
        print(type(watcher).__name__, watcher is policy.get_child_watcher())
        print(watcher.is_active(), watcher.attach_loop(loop))
        with watcher as current:
            print(current is watcher, watcher.remove_child_handler(42))
        print(watcher.close(), watcher.is_active())
        explicit = asyncio.PidfdChildWatcher()
        asyncio.set_child_watcher(explicit)
        print(policy.get_child_watcher() is explicit)
        policy.set_child_watcher(None)
        print(policy.get_child_watcher() is watcher)
finally:
    asyncio.set_event_loop_policy(None)
    loop.close()
