# Covers: ClassDef builtin.KeyError builtin.PermissionError builtin.OSError
class AppError(Exception):
    code = 1
    def __init__(self, msg, *, detail=None):
        super().__init__(msg); self.detail = detail
    def __str__(self): return f'[{self.code}] {self.args[0]}'
class NotFound(AppError, KeyError): code = 404
class Denied(AppError, PermissionError): code = 403
class Both(NotFound, Denied): pass
for e in (NotFound, Denied, Both):
    try: raise e('x', detail=e.__name__)
    except KeyError as x: print('key', x, x.detail, repr(x), isinstance(x, OSError), x.args)
    except OSError as x: print('os', x, x.detail, isinstance(x, LookupError))
print([c.__name__ for c in Both.__mro__])
class E(ValueError):
    def __init__(self, a, b): self.a = a; self.b = b
try: raise E(1, 2)
except ValueError as e: print(e.args, e.a, str(e), repr(e))
class W(Exception):
    @property
    def nice(self): return 'nice ' + str(self)
try:
    try: raise W('a', 1)
    except W as w: raise RuntimeError('b') from w
except RuntimeError as e: print(e.__cause__.nice, type(e.__cause__).__name__, e.__cause__.args)
class St(StopIteration): pass
print(issubclass(St, Exception), St(4).value)
class Os(OSError): pass
o = Os(2, 'gone', 'f'); print(o.errno, o.strerror, o.filename, o)
print(issubclass(Both, (int, KeyError)), Both.__bases__)
