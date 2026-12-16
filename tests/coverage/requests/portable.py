import requests
import codecs

p = requests.Request('POST', 'https://User:Pass@EXAMPLE.org/',
                     files={'upload': ('café.bin', b'a\x00z', 'application/octet-stream')}).prepare()
print(p.url)
print(p.headers['Content-Type'].split(';')[0])
print(len(p.body))
s = requests.Session()
print(s.prepare_request(requests.Request('GET', 'https://example.org',
                                        headers={'aCcEpT': None})).headers.get('Accept', 'missing'))
p = requests.Request('POST', 'https://example.org', data='', json={'x': 1}).prepare()
print(p.headers['Content-Length'])

r = requests.Response()
r.status_code = 200
r._content = b'caf\xe9\x00\xff'
r.encoding = 'ISO-8859-1'
print(r.text == 'café\x00ÿ')
print(len(r.content))
r.encoding = 'ascii'
print(r.text == 'caf\ufffd\x00\ufffd')
r.encoding = 'utf-8'
print(r.text == 'caf\ufffd\x00\ufffd')
print(codecs.decode(b'caf\xe9', 'latin1') == 'café')
print(codecs.decode(b'a\xffz', 'ascii', 'replace') == 'a\ufffdz')
print(codecs.decode(b'a\xffz', 'ascii', 'ignore') == 'az')
r.status_code = 404
print(r.ok)
r.headers['Location'] = '/next'
r.status_code = 308
print(r.is_permanent_redirect)
