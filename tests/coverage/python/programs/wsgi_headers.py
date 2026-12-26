# Covers: stdlib.wsgiref
# Calls: stdlib.wsgiref.headers.Headers stdlib.wsgiref.headers.Headers.add_header stdlib.wsgiref.headers.Headers.get stdlib.wsgiref.headers.Headers.get_all stdlib.wsgiref.headers.Headers.items stdlib.wsgiref.headers.Headers.keys stdlib.wsgiref.headers.Headers.setdefault stdlib.wsgiref.headers.Headers.values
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
