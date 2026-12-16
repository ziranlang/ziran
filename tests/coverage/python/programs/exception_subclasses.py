# Covers: ClassDef builtin.AttributeError builtin.Exception builtin.KeyError builtin.StopIteration builtin.SystemExit
class MissingAttribute(AttributeError):
    pass

class NestedMissing(MissingAttribute):
    pass

class MissingKey(KeyError):
    pass

class Finished(StopIteration):
    pass

class Exit(SystemExit):
    pass

class Custom(Exception):
    def __init__(self, message):
        self.detail = message.upper()

class Wrapped(MissingAttribute):
    def __init__(self, message):
        super().__init__('wrapped: ' + message)

for cls in [MissingAttribute, NestedMissing, MissingKey, Finished, Custom, Wrapped]:
    e = cls('x')
    print(type(e) is cls, e.args, str(e), repr(e))
    print(isinstance(e, Exception), issubclass(cls, Exception))
    try:
        raise e
    except cls as caught:
        print(caught is e, caught.__cause__ is None)

try:
    raise MissingAttribute
except MissingAttribute as e:
    print(e.args, str(e), type(e).__name__)

try:
    raise NestedMissing('descriptor')
except AttributeError as e:
    print(type(e).__name__, str(e))

print(Finished(42).value)
print(Exit().code, Exit(7).code, Exit(1, 2).code)
print(Custom('detail').detail)
