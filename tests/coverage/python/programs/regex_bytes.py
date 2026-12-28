# Covers: stdlib.re.compile stdlib.re.escape stdlib.re.findall stdlib.re.search stdlib.re.match stdlib.re.split stdlib.re.sub stdlib.re.subn stdlib.re.fullmatch stdlib.re.finditer
import re

pattern = re.compile(br'(?P<tag>[A-Z])=(\S+)')
data = b'\xc2\xa9 A=\xff\x00 B=\xc3\xa9!'
print(pattern.flags, pattern.pattern, pattern is re.compile(pattern.pattern))
print(re.compile('a', re.ASCII) is re.compile(b'a', re.ASCII))
print(re.compile(b'\xff') is re.compile(b'\xfe'), re.compile(b'a\x00') is re.compile(b'a'))
match = pattern.search(data, 2, len(data) - 1)
print(repr(match), repr(re.match(br".+", b"'\t\x00\xff")))
print(match.pos, match.endpos, match.regs, match.group('tag'), match.groups(), match[2])
print(match.expand(br'\g<tag>=\g<2>:<\g<0>>'))
print(match.expand(br'\2/\1'), pattern.findall(data))
print([(m.span(), m.group()) for m in re.finditer(b'', b'\xc3\xa9\xff')])
print(re.findall(b'(a)?(b)', b'b ab'), re.findall(b'(a)?b', b'b ab'))
print(re.findall(b'.', b'\xff\x00\xc3\xa9'), re.split(b'(,)|:', b'a,\xff:b,'))
print(re.sub(br'(\w+)', br'[\1]', b'a \xfe bb'))
print(re.subn(b'.', lambda item: item[0] * 2, b'\xff\x00a', count=2))
print(re.escape(b'\xf0+\x00? $'), re.fullmatch(b'\xff\x00', b'\xff\x00').span())
print(re.match(b'(.)', bytearray(b'\x80')).groups())
print(re.search(b'x', memoryview(b'ax')).span())
for call in (lambda: re.match('x', b'x'), lambda: re.search(b'x', 'x'),
             lambda: re.compile(b'x', re.UNICODE), lambda: re.compile(b'a', re.LOCALE | re.ASCII)):
    try:
        print(call())
    except (ValueError, TypeError) as error:
        print(type(error).__name__, str(error))

for pat, text, replacement in ((b'a', b'a', 'b'), ('a', 'a', b'b'), (b'x', b'a', 'b'),
                               (b'a', b'abc', lambda m: None), (b'a', b'ab', lambda m: 'c')):
    try:
        print(re.sub(pat, replacement, text))
    except TypeError as error:
        print(str(error))
subject = bytearray(b'xyz')
last = re.search(b'(yz)', subject)
del subject[1:]
print(last.span(), last.group(1), last.expand(br'<\1>'))
