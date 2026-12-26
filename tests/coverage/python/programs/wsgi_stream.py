# Covers: stdlib.wsgiref stdlib.io
# Calls: stdlib.wsgiref.util.FileWrapper
import wsgiref.util
from io import BytesIO
from wsgiref import util

source = BytesIO(b'0123456789')
wrapped = util.FileWrapper(source, blksize=3)
print(util is wsgiref.util, iter(wrapped) is wrapped, next(wrapped), list(wrapped))
print(next(wrapped, None), source.closed)
wrapped.close()
print(source.closed)
for bad in [[('name', 'line\nfeed')], [('bad\tname', '')], [('x', 4)], ()]:
    from wsgiref.headers import Headers
    try:
        Headers(bad)
    except (AssertionError, TypeError, ValueError) as exc:
        print(type(exc).__name__, str(exc))
