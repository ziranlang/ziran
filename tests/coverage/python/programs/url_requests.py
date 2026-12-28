# Covers: stdlib.urllib.request
from urllib import request, parse
import urllib.request
import urllib.parse

print(request is urllib.request, parse is urllib.parse)
r = request.Request(' <URL:HTTPS://ExAmple.ORG:8443?q=3#tag> ', headers={'x-ID': 'one'})
print(r.get_method(), r.type, r.host, r.selector, r.fragment, r.origin_req_host)
r.add_unredirected_header('X-Id', 'two')
r.add_header('content-LENGTH', '4')
print(r.get_header('X-id'), r.header_items(), r.has_header('Content-length'))
r.data = b'data'
print(r.get_method(), r.get_header('Content-length'), r.get_full_url())
r.set_proxy('proxy:80', 'http')
print(r.type, r.host, r.selector, r.has_proxy())
r.full_url = 'http://ex%61mple.org/a#b#c'
r.remove_header('X-id')
del r.data
print(r.get_method(), r.host, r.selector, r.fragment, r.header_items())
r.set_proxy('cache:80', 'http')
print(r.has_proxy(), r.selector)
print(request.Request('file:local', method='HEAD').get_method())
for path in ('//tmp/a b', '/a%é#b', 'a+b'):
    print(request.pathname2url(path), request.url2pathname(request.pathname2url(path)))
print(ascii(request.url2pathname('a%FF')), request.pathname2url(request.url2pathname('a%FF')))
for url in ('data:,A%00%FF+B', 'data:text/plain;charset="UTF-8",caf%C3%A9',
            'data:application/octet-stream;base64,AAEC%2Fw%3D%3D'):
    with request.urlopen(request.Request(url)) as result:
        info = result.info()
        print(result.geturl(), result.getcode(), result.status, result.read())
        print(info.get_content_type(), info.get_content_charset(), info['CONTENT-length'], info.items())
    print(result.closed)
for url in ('noscheme', 'data:text/plain\nX:bad,payload', 'data:missing'):
    try:
        request.urlopen(url)
    except ValueError as exc:
        print(str(exc))
