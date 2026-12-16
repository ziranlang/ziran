"""Pinned Requests JSON error comparisons, including original Unicode positions."""
import json
import requests

documents = [
    '', ' ', '{', '[', '{"a" 1}', '{"a":}', '{a:1}', '[1 2]',
    '{"a":1,}', '[1,]', '"unfinished', '"backslash\\', '"\\q"',
    '"\\u00X0"', '"line\nfeed"', '"nul\x00inside"', '01', '1.', '1e+',
    'true false', '{"😀": 1,}', '["😀",\n {"b":2 x}]', '\ufeff{}',
    r'"\u1234', r'"\\u1234', r'"\\\u1234', r'"\ud800\udc00',
    '{"é":"' + r'\u1234', r'"\u1234x'
]
for document in documents:
    response = requests.Response()
    response._content = document.encode('utf-8')
    response.encoding = 'utf-8'
    saved = response.json
    try:
        saved()
        print(json.dumps(['unexpected success', document]))
    except requests.JSONDecodeError as error:
        print(json.dumps([error.msg, error.doc, error.pos, error.lineno,
                          error.colno, str(error), list(error.args),
                          isinstance(error, requests.exceptions.InvalidJSONError),
                          isinstance(error, ValueError)]))

for document in documents[-6:]:
    try:
        json.loads(document)
        print('unexpected success')
    except json.JSONDecodeError as error:
        print(json.dumps([error.msg, error.doc, error.pos, error.lineno,
                          error.colno, str(error), list(error.args)]))

for document, position in [('😀x', 1), ('😀\n𐐀x', 3)]:
    error = requests.JSONDecodeError('bad', document, position)
    print(json.dumps([error.msg, error.doc, error.pos, error.lineno,
                      error.colno, str(error), list(error.args)]))

# Explicit byte fixtures avoid depending on a frontend's wide text encoder.
for encoded in [
    [255, 254, 91, 0, 34, 0, 233, 0, 61, 216, 0, 222, 34, 0, 44, 0, 55, 0, 93, 0],
    [0, 0, 254, 255, 0, 0, 0, 91, 0, 0, 0, 34, 0, 0, 0, 233, 0, 1, 246, 0,
     0, 0, 0, 34, 0, 0, 0, 44, 0, 0, 0, 55, 0, 0, 0, 93],
    [239, 187, 191, 91, 34, 195, 169, 240, 159, 152, 128, 34, 44, 55, 93]
]:
    response = requests.Response()
    response._content = bytes(encoded)
    saved = response.json
    print(json.dumps([saved(), response.encoding,
                      response._content_consumed,
                      requests.utils.guess_json_utf(response.content)]))

response = requests.Response()
response._content = bytes([255, 254, 123, 0, 34, 0, 61, 216, 0, 222,
                           34, 0, 58, 0, 49, 0, 44, 0, 125, 0])
try:
    response.json()
    print('unexpected success')
except requests.JSONDecodeError as error:
    print(json.dumps([error.msg, error.doc, error.pos, error.lineno,
                      error.colno, list(error.args)]))
