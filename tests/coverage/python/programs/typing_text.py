# Covers: stdlib.typing.Text stdlib.typing.Text.capitalize stdlib.typing.Text.casefold stdlib.typing.Text.center stdlib.typing.Text.count stdlib.typing.Text.encode stdlib.typing.Text.endswith stdlib.typing.Text.expandtabs stdlib.typing.Text.find stdlib.typing.Text.format stdlib.typing.Text.format_map stdlib.typing.Text.index stdlib.typing.Text.isalnum stdlib.typing.Text.isalpha stdlib.typing.Text.isascii stdlib.typing.Text.isdecimal stdlib.typing.Text.isdigit stdlib.typing.Text.isidentifier stdlib.typing.Text.islower stdlib.typing.Text.isnumeric stdlib.typing.Text.isprintable stdlib.typing.Text.isspace stdlib.typing.Text.istitle stdlib.typing.Text.isupper stdlib.typing.Text.join stdlib.typing.Text.ljust stdlib.typing.Text.lower stdlib.typing.Text.lstrip stdlib.typing.Text.maketrans stdlib.typing.Text.partition stdlib.typing.Text.removeprefix stdlib.typing.Text.removesuffix stdlib.typing.Text.replace stdlib.typing.Text.rfind stdlib.typing.Text.rindex stdlib.typing.Text.rjust stdlib.typing.Text.rpartition stdlib.typing.Text.rsplit stdlib.typing.Text.rstrip stdlib.typing.Text.split stdlib.typing.Text.splitlines stdlib.typing.Text.startswith stdlib.typing.Text.strip stdlib.typing.Text.swapcase stdlib.typing.Text.title stdlib.typing.Text.translate stdlib.typing.Text.upper stdlib.typing.Text.zfill
import typing as t

s = 'Aß\tcat 29!'
print(t.Text(s), t.Text is str)
print(t.Text.capitalize(s), t.Text.casefold(s), t.Text.lower(s), t.Text.upper(s), t.Text.swapcase(s), t.Text.title(s))
print(t.Text.center(s, 14), t.Text.ljust(s, 20), t.Text.rjust(s, 20), t.Text.zfill(s, 17))
print(t.Text.count(s, 'a'), t.Text.find(s, 'a'), t.Text.index(s, 'a'), t.Text.rfind(s, 'a'), t.Text.rindex(s, 'a'))
for value in ('Ünicode', 'abc', '42', 'Ⅳ', ' ', s):
    print(t.Text.isalnum(value), t.Text.isalpha(value), t.Text.isascii(value), t.Text.isdecimal(value), t.Text.isdigit(value), t.Text.isidentifier(value))
    print(t.Text.islower(value), t.Text.isnumeric(value), t.Text.isprintable(value), t.Text.isspace(value), t.Text.istitle(value), t.Text.isupper(value))
print(t.Text.split(s), t.Text.rsplit(s, None, 1), t.Text.splitlines(s + '\nline\r\n'))
print(t.Text.strip(s, 'A!'), t.Text.lstrip(s, 'A'), t.Text.rstrip(s, '!'))
print(t.Text.partition(s, 'a'), t.Text.rpartition(s, 'a'), t.Text.replace(s, 'cat', 'dog'))
print(t.Text.startswith(s, 'A'), t.Text.endswith(s, '!'), t.Text.removeprefix(s, 'A'), t.Text.removesuffix(s, '!'))
print(t.Text.join('-', ['a', 'b']), t.Text.expandtabs(s, 4), t.Text.encode(s))
print(t.Text.format('{:03}', 5), t.Text.format_map('{key}', {'key': 7}))
print(t.Text.translate(s, t.Text.maketrans('A!', 'B?')))
