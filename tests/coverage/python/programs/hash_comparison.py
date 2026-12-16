# Covers: stdlib.hmac builtin.TypeError builtin.BufferError
from hmac import compare_digest

for a, b in [('', ''), ('abc', 'abc'), ('a', 'ab'), (b'', b'\0'),
             (b'abc', bytearray(b'abc')), (memoryview(b'xc')[1:], b'c'),
             (memoryview(b'ab')[::-1], b'ba'), ('é', 'é'), ('é', ''), (b'', ''), (7, 7)]:
    try:
        print(compare_digest(a, b))
    except (BufferError, TypeError) as exc:
        print(type(exc).__name__)
