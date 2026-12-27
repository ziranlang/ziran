# Covers: stdlib.json.JSONEncoder.item_separator stdlib.json.JSONEncoder.key_separator
# Calls: stdlib.json.JSONEncoder.iterencode
import json

print(repr(json.JSONEncoder.item_separator), repr(json.JSONEncoder.key_separator))
for encoder in (json.JSONEncoder(), json.JSONEncoder(sort_keys=True, indent=2),
                json.JSONEncoder(ensure_ascii=False, separators=(',', ':'))):
    print(repr(encoder.item_separator), repr(encoder.key_separator))
    for obj in ([1, {}, [2], False, [], 'é'], {'x': [1, {'a': 2}], 'b': {}}, [], None, -3.5):
        parts = list(encoder.iterencode(obj))
        print(parts, ''.join(parts) == encoder.encode(obj))
encoder = json.JSONEncoder(default=sorted)
chunks = encoder.iterencode([0, {3, 1}])
print(next(chunks), list(chunks))
recursive = [1]
recursive.append(recursive)
chunks = encoder.iterencode(recursive)
try:
    for chunk in chunks:
        print(repr(chunk))
except ValueError as error:
    print(str(error))
encoder.item_separator = ' / '
encoder.key_separator = ' -> '
print(encoder.encode({'a': [2, 3]}))
