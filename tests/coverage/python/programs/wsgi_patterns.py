# Covers: stdlib.wsgiref.headers.re stdlib.wsgiref.headers.tspecials
from wsgiref.headers import *
import wsgiref.headers as headers
import re as regex

print(headers.re is re, headers.re is regex, headers.tspecials is tspecials)
print(Headers([('Name', 'value')]).items())
pattern = headers.tspecials
print(headers.re.findall(pattern, ''.join(chr(i) for i in range(32, 127))))
for value in ['token', 'a b', 'q=42', 'x/y', 'a+b', 'one,two', 'x\t', '[x]', 'π', 'quote"x', 'a\\b']:
    m = pattern.search(value)
    print(value, None if m is None else (m.group(), m.span()), headers.re.sub(pattern, '_', value))
