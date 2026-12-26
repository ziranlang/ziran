# Covers: builtin.OSError builtin.PermissionError builtin.FileNotFoundError builtin.ConnectionError
for a in ((2, 'x'), (13, 'y', 'f'), (99, 'z'), (17, 'e', 'a', None, 'b'), ('m',), (2,)):
    e = OSError(*a); print(type(e).__name__, e, e.args, e.errno, e.strerror, e.filename)
class My(OSError): pass
e = My(2, 'x'); print(type(e).__name__, e, isinstance(e, OSError), e.errno)
try: raise IOError(13, 'no')
except PermissionError as e: print('perm', e.errno)
print(type(FileNotFoundError(13, 'x')).__name__, type(ConnectionError(104, 'x')).__name__)
