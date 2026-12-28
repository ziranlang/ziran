import http
import urllib.parse
import xmlrpc.client
from xmlrpc import client

print(client is xmlrpc.client, client.urllib is urllib, client.http is http)
print(client.urllib.parse.urljoin('https://example.com/a/b', '../c?d=e'))
print(client.http.HTTPMethod.GET.value, client.http.HTTPStatus.FORBIDDEN.value)
old = client.http
client.http = None
from xmlrpc.client import http as changed
print(client.http, changed)
client.http = old
