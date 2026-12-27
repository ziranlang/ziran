# Covers: stdlib.asyncio.EventLoop stdlib.asyncio.SelectorEventLoop stdlib.asyncio.get_running_loop stdlib.asyncio.get_event_loop
# Calls: stdlib.asyncio.EventLoop.add_reader stdlib.asyncio.EventLoop.add_writer stdlib.asyncio.EventLoop.call_at stdlib.asyncio.EventLoop.call_later stdlib.asyncio.EventLoop.call_soon stdlib.asyncio.EventLoop.close stdlib.asyncio.EventLoop.create_future stdlib.asyncio.EventLoop.is_running stdlib.asyncio.EventLoop.remove_reader stdlib.asyncio.EventLoop.remove_writer stdlib.asyncio.EventLoop.run_forever stdlib.asyncio.EventLoop.stop stdlib.asyncio.EventLoop.time stdlib.asyncio.SelectorEventLoop.add_reader stdlib.asyncio.SelectorEventLoop.add_writer stdlib.asyncio.SelectorEventLoop.call_at stdlib.asyncio.SelectorEventLoop.call_later stdlib.asyncio.SelectorEventLoop.call_soon stdlib.asyncio.SelectorEventLoop.close stdlib.asyncio.SelectorEventLoop.create_future stdlib.asyncio.SelectorEventLoop.is_running stdlib.asyncio.SelectorEventLoop.remove_reader stdlib.asyncio.SelectorEventLoop.remove_writer stdlib.asyncio.SelectorEventLoop.run_forever stdlib.asyncio.SelectorEventLoop.stop stdlib.asyncio.SelectorEventLoop.time
import asyncio
import contextvars
import os


def run(loop):
    rd, wr = os.pipe()
    try:
        var = contextvars.ContextVar('value')
        var.set('initial')
        seen = []

        def writer():
            seen.append(('write', loop.remove_writer(wr), loop.remove_writer(wr)))
            os.write(wr, b'hello')

        def reader(n):
            seen.append((os.read(rd, n), loop.remove_reader(rd), loop.remove_reader(rd)))
            loop.stop()

        def tick():
            print(loop.is_running(), asyncio.get_running_loop() is loop,
                  asyncio.get_event_loop() is loop, var.get())
            try:
                loop.close()
            except RuntimeError as e:
                print(e)
            loop.call_soon(seen.append, 'next')

        print(loop.add_reader(rd, print, 'obsolete'), loop.add_reader(rd, reader, 5))
        print(loop.add_writer(wr, writer))
        future = loop.create_future()

        def completed(done):
            seen.append((done is future, done.result(), done.get_loop() is loop, var.get()))

        future.add_done_callback(completed)
        loop.call_soon(tick)
        loop.call_soon(future.set_result, 42)
        loop.call_later(0, seen.append, 'timer')
        skip = loop.call_at(loop.time() - 1, print, 'cancelled')
        skip.cancel()
        var.set('later')
        timeout = loop.call_later(2, loop.stop)
        print(loop.run_forever(), loop.is_running(), seen)
        timeout.cancel()
        loop.stop()
        loop.call_soon(loop.call_soon, loop.stop)
        loop.run_forever()
        loop.call_soon(print, 'second batch')
        loop.run_forever()
        print(var.get())
    finally:
        loop.close()
        os.close(rd)
        os.close(wr)


first = asyncio.SelectorEventLoop()
run(first)
second = asyncio.EventLoop()
run(second)
