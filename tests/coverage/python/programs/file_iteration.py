# Covers: builtin.open builtin.iter builtin.next
with open('lines.txt', 'wb') as stream:
    stream.write('é\r\n\nπ\rlast'.encode())
for mode in ('r', 'rb'):
    with open('lines.txt', mode) as stream:
        print(iter(stream) is stream, next(stream), stream.readline())
        print(list(stream), next(stream, 'end'))
        stream.seek(0)
        for line in stream:
            print(repr(line))
            break
        print([line for line in stream])
        try:
            next(stream)
        except StopIteration as error:
            print(type(error).__name__, error.args)
    for operation in (iter, next):
        try:
            operation(stream)
        except ValueError as error:
            print(type(error).__name__)
