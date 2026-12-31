# Covers: stdlib.asyncio.DefaultEventLoopPolicy stdlib.asyncio.AbstractChildWatcher
# Calls: stdlib.asyncio.DefaultEventLoopPolicy.get_child_watcher stdlib.asyncio.DefaultEventLoopPolicy.set_child_watcher
import asyncio
import warnings


# Subclass deprecation is separate from the policy warnings below.
with warnings.catch_warnings():
    warnings.simplefilter('ignore', DeprecationWarning)

    class Watcher(asyncio.AbstractChildWatcher):
        def __init__(self, name):
            self.name = name

        def attach_loop(self, loop):
            print(self.name, 'attached', loop is first, loop is second, loop is None)

        def close(self):
            print(self.name, 'closed')


policy = asyncio.DefaultEventLoopPolicy()
first = policy.new_event_loop()
second = policy.new_event_loop()
left = Watcher('left')
right = Watcher('right')
try:
    with warnings.catch_warnings(record=True) as observed:
        warnings.simplefilter('always')
        policy.set_event_loop(first)
        print(policy.set_child_watcher(left), policy.get_child_watcher() is left)
        policy.set_event_loop(second)
        try:
            policy.set_child_watcher(object())
        except AssertionError:
            print('invalid', policy.get_child_watcher() is left)
        policy.set_child_watcher(right)
        policy.set_event_loop(None)
        policy.set_event_loop(first)
        policy.set_child_watcher(None)
        policy.set_event_loop(None)
        print([(item.category.__name__, str(item.message)) for item in observed])
finally:
    first.close()
    second.close()
