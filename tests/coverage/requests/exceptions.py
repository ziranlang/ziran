import requests

e = requests.ConnectTimeout('retry')
assert isinstance(e, requests.ConnectionError)
assert isinstance(e, requests.Timeout)
assert isinstance(e, OSError)
assert isinstance(e.args, tuple)
assert requests.ConnectTimeout.__bases__[1] is requests.Timeout
try:
    raise e
except requests.Timeout as caught:
    assert caught is e

for name in ['MissingSchema', 'InvalidSchema', 'InvalidURL', 'InvalidHeader']:
    cls = getattr(requests.exceptions, name)
    assert isinstance(cls('bad'), ValueError)

e = requests.JSONDecodeError('bad', 'a\nb', 2)
assert isinstance(e, requests.exceptions.InvalidJSONError)
assert isinstance(e, ValueError)
assert e.lineno == 2 and e.colno == 1
assert isinstance(requests.FileModeWarning('binary'), DeprecationWarning)
assert isinstance(requests.exceptions.StreamConsumedError('used'), TypeError)

try:
    requests.Request('GET', 'example.org').prepare()
except ValueError as caught:
    assert isinstance(caught, requests.exceptions.MissingSchema)

r = requests.Response()
r.status_code = 404
r.reason = 'Not Found'
r.url = 'https://example.org/'
try:
    r.raise_for_status()
except requests.RequestException as caught:
    assert caught.response is r
    assert isinstance(caught, requests.HTTPError)

print('PASS Requests exception bases, instances and catches')
