# Covers: stdlib._string
import _string
from _string import formatter_field_name_split

for template in ['', 'a{{b}}c', '{}{}tail', '{item.parts[2]!r:>{width}}',
                 '{v:{width}.{precision}f}', '{a[b:c]}', '{name!🐍}']:
    print(list(_string.formatter_parser(template)))
for field in ['name.part[2][x].end', '001[012]', '[0]', '٤٢[２]', '0.01']:
    name, parts = formatter_field_name_split(field)
    print(repr(name), list(parts))
items = _string.formatter_parser('ok{x}bad{')
print(next(items))
try:
    next(items)
except ValueError as err:
    print(str(err))
for field in ['a[b]z', 'a..b', 'a[', 'b[]']:
    first, parts = formatter_field_name_split(field)
    try:
        print(list(parts))
    except ValueError as err:
        print(first, str(err))
