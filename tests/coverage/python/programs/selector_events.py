# Covers: stdlib.selectors stdlib.os.pipe stdlib.os.fdopen
import os
import selectors

print(selectors.DefaultSelector is selectors.EpollSelector)
for cls in (selectors.SelectSelector, selectors.PollSelector, selectors.DefaultSelector):
    r, w = os.pipe()
    with os.fdopen(r, 'rb') as stream, cls() as selector:
        key = selector.register(stream, selectors.EVENT_READ, 'r')
        print(key.fileobj is stream, key.fd == r, key.events, key.data)
        print(selector.get_key(r) == key, selector.get_map()[stream] == key, len(selector.get_map()))
        print(selector.select(0))
        other = selector.register(w, selectors.EVENT_WRITE, 'w')
        print(selector.select(0) == [(other, selectors.EVENT_WRITE)])
        print(selector.unregister(w) == other)
        key = selector.modify(stream, selectors.EVENT_READ, b'payload')
        print(key.data, selector.get_key(r) == key)
        os.write(w, b'foo')
        print(selector.select(0.5) == [(key, selectors.EVENT_READ)], stream.read(3))
        print(selector.select(0))
        for action in (lambda: selector.register(r, 1), lambda: selector.register(w, 0),
                       lambda: selector.unregister(w), lambda: selector.get_key(w)):
            try:
                action()
            except Exception as error:
                print(type(error).__name__)
        os.close(w)
        print(selector.select(0) == [(key, selectors.EVENT_READ)])
        print(selector.unregister(r) == key, len(selector.get_map()))
    print(selector.get_map() is None)
