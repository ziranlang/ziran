# Covers: stdlib.asyncio.DefaultEventLoopPolicy stdlib.asyncio.get_event_loop stdlib.asyncio.new_event_loop stdlib.asyncio.set_event_loop stdlib.asyncio.get_event_loop_policy stdlib.asyncio.set_event_loop_policy
# Calls: stdlib.asyncio.DefaultEventLoopPolicy.get_event_loop stdlib.asyncio.DefaultEventLoopPolicy.new_event_loop stdlib.asyncio.DefaultEventLoopPolicy.set_event_loop
import asyncio

policy = asyncio.DefaultEventLoopPolicy()
old = asyncio.get_event_loop_policy()
print(asyncio.set_event_loop_policy(policy), asyncio.get_event_loop_policy() is policy)
first = asyncio.new_event_loop()
second = policy.new_event_loop()
try:
    print(isinstance(second, asyncio.SelectorEventLoop), first is second)
    print(policy.set_event_loop(first), asyncio.get_event_loop() is first)
    print(asyncio.set_event_loop(second), policy.get_event_loop() is second)
    print(policy.set_event_loop(None))
    try:
        asyncio.get_event_loop()
    except RuntimeError as e:
        print(e)
    for setter in (asyncio.set_event_loop_policy, policy.set_event_loop):
        try:
            setter('bad')
        except TypeError as e:
            print(e)
finally:
    first.close()
    second.close()
    asyncio.set_event_loop_policy(old)
print(asyncio.get_event_loop_policy() is old)
