"""Real Requests transport calls; adapter.mjs supplies the loopback base URL."""
import json
import requests

BASE = "@BASE@"

r = requests.post(BASE + '/echo?adapter', data=bytes([0, 128, 255, 13, 10, 233]))
print(json.dumps([r.status_code, list(r.content), r.headers.get('X-Reply')]))

r = requests.get(BASE + '/latin1?adapter')
initial = r.text
r.encoding = 'ascii'
ascii_text = r.text
r.encoding = 'utf-8'
print(json.dumps([list(r.content), initial, ascii_text, r.text]))

r = requests.get(BASE + '/json?adapter')
saved = r.json
print(json.dumps([r.json(), saved()]))

r = requests.post(BASE + '/multipart?adapter', data={'title': 'café'},
                  files={'upload': ('café.bin', bytes([0, 128, 255, 13, 10]),
                                    'application/octet-stream')})
print(json.dumps(r.json()))

r = requests.get(BASE + '/missing?adapter')
try:
    r.raise_for_status()
    print(json.dumps(['missing HTTPError']))
except requests.HTTPError as error:
    print(json.dumps([r.status_code, r.ok, error.response is r]))

try:
    requests.get(BASE + '/slow?adapter', timeout=0.08)
    print(json.dumps(['missing Timeout']))
except requests.Timeout:
    print(json.dumps(['Timeout']))
