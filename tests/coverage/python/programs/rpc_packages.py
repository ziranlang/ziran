# Covers: stdlib.xmlrpc.client.http stdlib.xmlrpc.client.urllib
from xmlrpc.client import http, urllib
import xmlrpc.client as rpc

url = 'https://user:p%40ss@example.org:8080/a%20b?q=%CF%80'
parts = rpc.urllib.parse.urlsplit(url)
print(parts.scheme, parts.hostname, parts.port, urllib.parse.unquote(parts.password))
print(urllib.parse.unquote(parts.path), rpc.urllib.parse.parse_qsl(parts.query))
for code in (200, 401, 500):
    status = rpc.http.HTTPStatus(code)
    print(http.HTTPMethod.POST.value, status.phrase, status.is_success, status.is_server_error)

import http as web
import urllib.parse as parser
print(rpc.http is web is http, rpc.urllib is urllib, rpc.urllib.parse is parser)
print(parser.urlunsplit(parts))
