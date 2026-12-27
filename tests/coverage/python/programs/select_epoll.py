# Covers: stdlib.select stdlib.os.pipe stdlib.os.dup stdlib.os.get_inheritable
import os
import select

r, w = os.pipe()
with select.epoll(1, select.EPOLL_CLOEXEC) as queue:
    print(queue.closed, os.get_inheritable(queue.fileno()))
    queue.register(r, select.EPOLLIN | select.EPOLLONESHOT)
    print(queue.poll(0))
    os.write(w, b'first')
    print(queue.poll(0, 1) == [(r, select.EPOLLIN)], queue.poll(0))
    queue.modify(r, select.EPOLLIN | select.EPOLLET)
    print(queue.poll(0) == [(r, select.EPOLLIN)], queue.poll(0))
    print(os.read(r, 5))
    os.write(w, b'again')
    with select.epoll.fromfd(os.dup(queue.fileno())) as alias:
        print(alias.poll(0) == [(r, select.EPOLLIN)], os.read(r, 5))
    print(alias.closed, queue.closed)
    for action in (lambda: queue.register(r), lambda: queue.modify(w, 1),
                   lambda: queue.poll(0, 0), lambda: queue.register(queue.fileno())):
        try:
            action()
        except Exception as error:
            print(type(error).__name__, str(error))
    os.close(w)
    print(queue.poll(timeout=0) == [(r, select.EPOLLHUP)])
    print(queue.unregister(r), queue.poll(0))
os.close(r)
print(queue.closed, queue.close())
for action in (queue.fileno, lambda: queue.poll(0), lambda: select.epoll(0),
               lambda: select.epoll(1, 2)):
    try:
        action()
    except Exception as error:
        print(type(error).__name__, str(error))
