# Covers: stdlib.wsgiref
from wsgiref.headers import Headers

pairs = [('X', 'first'), ('x', 'second'), ('Empty', '')]
h = Headers(pairs)
print(len(h), h['x'], h['missing'], 'EMPTY' in h, h.get_all('X'))
print(h.setdefault('x', 'extra'), h.setdefault('Vary', 'Accept'))
h['X'] = 'café'
del h['missing']
h.add_header('Content-Disposition', 'attachment', file_name='a"b\\c', inline=None)
print(h.keys(), h.values(), h.items(), pairs, repr(h), repr(str(h)), bytes(h))
del h['empty']
print(pairs, h.get('empty', 'absent'))
