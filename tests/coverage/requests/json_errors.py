"""Pinned Requests JSON error comparisons, including original Unicode positions."""
import json
import requests

documents = [
    '', ' ', '{', '[', '{"a" 1}', '{"a":}', '{a:1}', '[1 2]',
    '{"a":1,}', '[1,]', '"unfinished', '"backslash\\', '"\\q"',
    '"\\u00X0"', '"line\nfeed"', '"nul\x00inside"', '01', '1.', '1e+',
    'true false', '{"😀": 1,}', '["😀",\n {"b":2 x}]', '\ufeff{}'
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

for document, position in [('😀x', 1), ('😀\n𐐀x', 3)]:
    error = requests.JSONDecodeError('bad', document, position)
    print(json.dumps([error.msg, error.doc, error.pos, error.lineno,
                      error.colno, str(error), list(error.args)]))
