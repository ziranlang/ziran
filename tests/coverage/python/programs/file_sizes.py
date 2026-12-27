# Covers: builtin.open
with open('data.bin', 'w+b') as stream:
    stream.write(b'abcdefghijk')
    stream.flush()
    with open('data.bin', 'rb') as other:
        print(stream.truncate(3), stream.tell(), other.read())
        print(stream.truncate(100), stream.tell(), len(other.read()))
        stream.seek(1)
        print(stream.truncate(), stream.tell())
        stream.seek(0)
        print(stream.read())
        try:
            stream.truncate(-1)
        except OSError as error:
            print(str(error))
with open('data.bin', 'rb') as stream:
    try:
        stream.truncate(1)
    except (OSError, ValueError) as error:
        print(type(error).__name__, str(error), isinstance(error, OSError), isinstance(error, ValueError))
for mode in ('rb', 'r', 'wb', 'w'):
    with open('data.bin', mode) as stream:
        try:
            if stream.readable():
                stream.write(b'a' if 'b' in mode else 'a')
            else:
                stream.read()
        except OSError as error:
            print(mode, type(error).__name__, str(error))
