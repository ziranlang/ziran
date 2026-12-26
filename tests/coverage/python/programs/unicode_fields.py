# Covers: builtin.UnicodeDecodeError builtin.UnicodeEncodeError builtin.UnicodeTranslateError
# Reads: builtin.UnicodeDecodeError.encoding builtin.UnicodeDecodeError.end builtin.UnicodeDecodeError.object builtin.UnicodeDecodeError.reason builtin.UnicodeDecodeError.start builtin.UnicodeEncodeError.encoding builtin.UnicodeEncodeError.end builtin.UnicodeEncodeError.object builtin.UnicodeEncodeError.reason builtin.UnicodeEncodeError.start builtin.UnicodeTranslateError.encoding builtin.UnicodeTranslateError.end builtin.UnicodeTranslateError.object builtin.UnicodeTranslateError.reason builtin.UnicodeTranslateError.start
for error in (UnicodeDecodeError('utf-8', b'ab\xff', 2, 3, 'invalid'),
              UnicodeEncodeError('ascii', 'aé', 1, 2, 'not supported'),
              UnicodeTranslateError('a😀', 1, 2, 'unmapped')):
    print(type(error).__name__, error.encoding, error.object, error.start, error.end, error.reason)
    print(str(error), error.args)
for start, end in ((0, 1), (1, 2), (0, 2), (2, 3), (-1, 0)):
    print(str(UnicodeDecodeError('ascii', b'az', start, end, 'bad')))
    print(str(UnicodeEncodeError('ascii', 'a界', start, end, 'bad')))
    print(str(UnicodeTranslateError('a界', start, end, 'bad')))
for cls, args in ((UnicodeDecodeError, (None, b'a', 0, 1, 'invalid')),
                  (UnicodeEncodeError, ('ascii', b'a', 0, 1, 'invalid')),
                  (UnicodeTranslateError, ('a', None, 1, 'invalid')),
                  (UnicodeDecodeError, ('ascii', 'foo', 0, 1, 'invalid')),
                  (UnicodeTranslateError, ('a', 1, 2, None)),
                  (UnicodeTranslateError, ()), (UnicodeDecodeError, ())):
    try:
        cls(*args)
    except TypeError as error:
        print(str(error))
error = UnicodeDecodeError('latin1', bytearray(b'xy'), 1, 2, 'bad')
print(error.object, error.args, str(error))
