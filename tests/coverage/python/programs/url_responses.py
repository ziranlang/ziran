# Covers: stdlib.urllib.response stdlib.urllib.error
from io import BytesIO
from urllib import response, error
import urllib.error as errors
from urllib.response import addinfourl

print(errors is error, response.addinfourl is addinfourl)
headers = {'X-Test': 'value'}
with response.addinfourl(BytesIO(b'first\nsecond\nend'), headers, 'data:,test', 206) as stream:
    print(stream.status, stream.getcode(), stream.geturl(), stream.info() is headers)
    print(stream.read(2), stream.readline(), list(stream))
print(stream.closed, stream.fp is stream.file)
try:
    with stream:
        print('unexpected reopen')
except ValueError as exc:
    print(str(exc))


def hook(fp, message):
    print(message, fp.closed)
    raise RuntimeError('hook failed')


fp = BytesIO(b'body')
wrapped = response.addclosehook(fp, hook, fp, 'closing')
try:
    wrapped.close()
except RuntimeError as exc:
    print(str(exc))
wrapped.close()
print(fp.closed)
for exc in (error.URLError('offline', 'path'), error.ContentTooShortError('truncated', b'x')):
    print(isinstance(exc, OSError), exc.reason, exc.args, str(exc), exc.filename)
    print(getattr(exc, 'content', None))
for body in (BytesIO(b'gone'), None):
    try:
        raise error.HTTPError('http://example.org/page', 404, 'Missing', headers, body)
    except error.URLError as err:
        print(isinstance(err, addinfourl), err.status, err.reason, str(err), repr(err))
        print(err.geturl(), err.filename, err.info() is headers, err.read())
        err.headers = {'X-New': 'yes'}
        print(err.hdrs, err.info())
        err.close()
        print(err.closed)
