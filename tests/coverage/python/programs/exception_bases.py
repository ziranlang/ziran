# Covers: builtin.ExceptionGroup builtin.issubclass builtin.isinstance stdlib.wave stdlib.xmlrpc
import wave
from xmlrpc.client import Error

for cls, other in [(wave.Error, Error), (Error, wave.Error)]:
    err = cls('example')
    print(issubclass(cls, other), isinstance(err, other), isinstance(err, Exception))
    try:
        raise err
    except other:
        print('wrong handler')
    except cls as caught:
        print(caught is err)
print(ExceptionGroup.__base__ is BaseExceptionGroup)
print(ExceptionGroup.__bases__ == (BaseExceptionGroup, Exception))
print(issubclass(ExceptionGroup, Exception), issubclass(BaseExceptionGroup, Exception))
try:
    raise ExceptionGroup('test', [KeyError('x')])
except (ArithmeticError, Exception) as group:
    print(isinstance(group, BaseExceptionGroup), isinstance(group, Exception))
