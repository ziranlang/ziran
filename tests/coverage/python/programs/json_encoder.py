# Covers: stdlib.json.JSONEncoder
# Calls: stdlib.json.JSONEncoder.encode stdlib.json.JSONEncoder.default
import json

encoder = json.JSONEncoder(ensure_ascii=False, sort_keys=True, separators=(',', ':'))
print(encoder.encode({'z': [True, None, 'é'], 'a': 2}))
print(encoder.encode(['abc', '\t', -4, {}]))
try:
    encoder.default({1, 2})
except TypeError as error:
    print(str(error))
try:
    encoder.encode([b'x'])
except TypeError as error:
    print(str(error))
