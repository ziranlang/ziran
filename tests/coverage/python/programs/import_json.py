# Covers: stdlib.json stdlib.json.JSONDecodeError
import json
print(json.loads('{"user": [true, 7]}')['user'][1])
value = json.loads('{"name": "café", "n": [1, 2, null, false]}')
print(json.dumps(value, sort_keys=True))
print(json.dumps(value, indent=2, ensure_ascii=False))
try:
    json.loads('not json')
except json.JSONDecodeError:
    print('invalid JSON')
