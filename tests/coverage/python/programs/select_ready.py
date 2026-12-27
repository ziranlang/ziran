# Covers: stdlib.select stdlib.os.pipe stdlib.os.write stdlib.os.read stdlib.os.eventfd
import os
import select

read, write = os.pipe()
stream = os.fdopen(read, 'rb', closefd=False)
print(select.select([stream], [write], [read], 0) == ([], [write], []))
os.write(write, b'abc')
r, w, x = select.select((stream, read, stream), (), [write])
print(r == [stream, read, stream], w, x, os.read(read, 3))
p = select.poll()
print(p.register(stream), p.register(write, select.POLLOUT))
print(p.poll(0) == [(write, select.POLLOUT)])
p.modify(write, select.POLLIN)
print(p.poll(0))
os.write(write, b'data')
print(p.poll(0) == [(read, select.POLLIN)])
p.unregister(write)
os.close(write)
print(p.poll(0) == [(read, select.POLLIN | select.POLLHUP)])
print(os.read(read, 4), p.poll(0) == [(read, select.POLLHUP)])
print(select.select([stream], [], [], 0.1) == ([stream], [], []))
stream.close()
os.close(read)
print(p.poll(0) == [(read, select.POLLNVAL)])
p.unregister(read)
fd = os.eventfd(0)
p.register(fd)
print(p.poll(0) == [(fd, select.POLLOUT)])
os.eventfd_write(fd, 3)
print(p.poll(0) == [(fd, select.POLLIN | select.POLLOUT)])
print(os.eventfd_read(fd))
os.close(fd)
for action in (lambda: p.modify(70, 1), lambda: p.unregister(71),
               lambda: p.register(5, -1), lambda: p.register(5, 65536),
               lambda: select.select([-1], [], [], 0),
               lambda: select.select([1024], [], [], 0),
               lambda: select.select([], [], [], -1)):
    try:
        action()
    except Exception as error:
        print(type(error).__name__, str(error))
