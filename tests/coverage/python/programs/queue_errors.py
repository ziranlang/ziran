# Covers: stdlib.queue.Empty stdlib.queue.Full stdlib.queue.ShutDown
# Calls: stdlib.queue.Full.add_note stdlib.queue.Full.with_traceback stdlib.queue.ShutDown.add_note stdlib.queue.ShutDown.with_traceback
import queue

for kind in (queue.Empty, queue.Full, queue.ShutDown):
    exc = kind('pending', 2)
    print(exc.args, exc.add_note('worker'), exc.__notes__, exc.with_traceback(None) is exc)
