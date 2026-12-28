# Covers: stdlib.urllib.request stdlib.urllib.error
import os
from io import BytesIO
from urllib import error, request, response


def progress(count, block, size):
    print('read', count, block, size)


path = 'url local.txt'
url = 'file:' + request.pathname2url(path)
with open(path, 'wb') as fp:
    fp.write(b'abc\x00\xff')
try:
    with request.urlopen(url) as fp:
        print(fp.read(), fp.geturl(), fp.status, fp.headers.get_content_type())
        print(fp.headers['Content-length'], fp.headers['Last-modified'].endswith(' GMT'))
    print(request.urlretrieve(url)[0])
    name, headers = request.urlretrieve(url, 'result.dat', progress)
    with open(name, 'rb') as fp:
        print(name, headers['content-type'], fp.read())
    os.remove(name)
finally:
    os.remove(path)
try:
    request.urlopen(url)
except error.URLError as exc:
    print(isinstance(exc.reason, FileNotFoundError), exc.reason.errno)
name, headers = request.urlretrieve('data:,' + 'abc' * 3000, reporthook=progress)
with open(name, 'rb') as fp:
    print(len(fp.read()), headers['Content-Length'])
request.urlcleanup()
print(os.path.exists(name))


class Truncated(request.BaseHandler):
    def sample_request(self, req):
        req.add_header('X-Size', '7')
        return req

    def sample_open(self, req):
        with self.parent.open('data:,' + 'x' * int(req.get_header('X-size'))) as original:
            return response.addinfourl(BytesIO(b'abc'), original.headers, req.full_url)

    def sample_response(self, req, result):
        print(result.geturl(), req.get_method(), result.headers['Content-Length'])
        return result


request.install_opener(request.build_opener(Truncated()))
try:
    request.urlretrieve('sample:item', 'partial.dat', progress, b'input')
except error.ContentTooShortError as exc:
    print(str(exc), exc.content[0])
    with open(exc.content[0], 'rb') as fp:
        print(fp.read())
finally:
    os.remove('partial.dat')
    request.urlcleanup()
