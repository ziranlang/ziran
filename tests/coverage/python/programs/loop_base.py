# Covers: stdlib.asyncio.BaseEventLoop
# Calls: stdlib.asyncio.BaseEventLoop.run_forever
import asyncio

# The base class has no selector of its own. A failed first iteration must
# leave neither a running loop nor a stale stop request behind.
base = asyncio.BaseEventLoop()
base.stop()
try:
    base.run_forever()
except AttributeError as exc:
    print(str(exc), base.is_running(), base._stopping)
try:
    asyncio.get_running_loop()
except RuntimeError as exc:
    print(str(exc))
base.close()
try:
    base.run_forever()
except RuntimeError as exc:
    print(str(exc), base.is_closed())
