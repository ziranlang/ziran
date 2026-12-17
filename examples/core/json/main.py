import json
import binding as reader

try:
    json.loads('{"size":16,}')
except json.JSONDecodeError as err:
    print("trailing-object-comma", err.pos)

saved = {"theme": "dark", "size": 12}
saved.update(json.loads('{"size":16}'))
print(saved["theme"], saved["size"])

exact = reader.read(
    '{"id":123456789012345678901}',
    reader.record("onNumber", lambda text, _is_int: text),
)
if exact.ok:
    print(exact.value.id)
