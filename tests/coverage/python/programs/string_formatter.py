# Covers: stdlib.string.Formatter stdlib.string.Formatter.check_unused_args stdlib.string.Formatter.convert_field stdlib.string.Formatter.format stdlib.string.Formatter.format_field stdlib.string.Formatter.get_field stdlib.string.Formatter.get_value stdlib.string.Formatter.parse stdlib.string.Formatter.vformat
import string

f = string.Formatter()
print(string.Formatter.format(f, '{1} {0} {who}', 'east', 'west', who='north'))
print(string.Formatter.vformat(f, '{0[1]} {other:03d}', (['a', 'b'],), {'other': 5}))
print(string.Formatter.format_field(f, 42, '04x'))
print(string.Formatter.convert_field(f, 'Café', 'a'), string.Formatter.convert_field(f, 5, 's'))
print(string.Formatter.get_value(f, 1, ('x', 'y'), {}))
print(string.Formatter.get_field(f, 'item[0]', (), {'item': [3, 4]}))
print(list(string.Formatter.parse(f, 'abc {{name}} {0:>3} {a!r}')))
print(string.Formatter.check_unused_args(f, {0}, ('arg',), {'extra': 9}))
print(f.format('{:{}}', 5, '03d'))
for text in ('{0} {}', '{} {0}', '{0!z}', '{0:{1:{2}}}'):
    try:
        print(f.format(text, 5, 4, 3))
    except ValueError as exc:
        print(str(exc))

class Tracking(string.Formatter):
    def convert_field(self, value, conversion):
        if conversion == 'u':
            return value.upper()
        return super().convert_field(value, conversion)

    def check_unused_args(self, used_args, args, kwargs):
        print(0 in used_args, 'who' in used_args, 'width' in used_args, 'extra' in used_args)

print(Tracking().format('{who!u:>{width}} {0!r}', 'done', who='Ada', width=5, extra=True))
