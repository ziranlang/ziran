# Covers: stdlib.collections.UserString.maketrans
# Calls: stdlib.collections.UserString.capitalize stdlib.collections.UserString.casefold stdlib.collections.UserString.center stdlib.collections.UserString.count stdlib.collections.UserString.encode stdlib.collections.UserString.endswith stdlib.collections.UserString.expandtabs stdlib.collections.UserString.format stdlib.collections.UserString.format_map stdlib.collections.UserString.index stdlib.collections.UserString.isalnum stdlib.collections.UserString.isascii stdlib.collections.UserString.isdecimal stdlib.collections.UserString.isdigit stdlib.collections.UserString.isidentifier stdlib.collections.UserString.islower stdlib.collections.UserString.isnumeric stdlib.collections.UserString.isprintable stdlib.collections.UserString.isspace stdlib.collections.UserString.istitle stdlib.collections.UserString.isupper stdlib.collections.UserString.join stdlib.collections.UserString.ljust stdlib.collections.UserString.lstrip stdlib.collections.UserString.partition stdlib.collections.UserString.removeprefix stdlib.collections.UserString.removesuffix stdlib.collections.UserString.rfind stdlib.collections.UserString.rindex stdlib.collections.UserString.rjust stdlib.collections.UserString.rpartition stdlib.collections.UserString.rsplit stdlib.collections.UserString.rstrip stdlib.collections.UserString.splitlines stdlib.collections.UserString.strip stdlib.collections.UserString.swapcase stdlib.collections.UserString.title stdlib.collections.UserString.translate stdlib.collections.UserString.zfill
from collections import UserString

text = UserString('Río Río')
print(text.capitalize(), text.casefold(), text.swapcase(), text.title())
print(text.count('ío'), text.index('R'), text.rfind('R'), text.rindex('ío'))
print(text.center(11, '*'), text.ljust(9, '.'), text.rjust(9, '.'), text.zfill(10))
print(text.partition('o'), text.rpartition('R'), text.rsplit('í', 1))
print(text.replace('R', 'r', 1), text.removeprefix('Rí'), text.removesuffix('ío'))
print(text.lstrip('Rí'), text.rstrip('ío'), text.strip('Río'))
print(text.endswith(('z', 'ío')), text.join(('a', 'b')), text.encode('utf-8'))
table = text.maketrans('Rí', 'AU')
print(UserString.maketrans("abc", "xyz")[98])
print(table[82], table[237], text.translate(table))
text = UserString('a\tb\r\nc\n')
print(text.expandtabs(4), text.splitlines(True))
text = UserString('{name}-{value}')
print(text.format(name='row', value=5), text.format_map({'name': 'col', 'value': 9}))
for word in ('', '123', 'Naïve', 'ä', 'A_3', ' ', '\n'):
    text = UserString(word)
    print(text.isalnum(), text.isascii(), text.isdecimal(), text.isdigit(), text.isidentifier(),
          text.islower(), text.isnumeric(), text.isprintable(), text.isspace(), text.istitle(), text.isupper())
