# Covers: stdlib.socket
import socket

left, right = socket.socketpair()
with left, right:
    reader = left.makefile('rb', 4)
    writer = left.makefile('wb', 8)
    fd = left.fileno()
    left.close()
    print(left.fileno() == fd, reader.fileno() == fd, writer.fileno() == fd)
    right.sendall(b'hello\r\nworld\nlast')
    right.shutdown(socket.SHUT_WR)
    print(reader.readline(3), reader.readline(), reader.readline(2), reader.read(), reader.readline())
    print(reader.close(), left.fileno() == fd)
    print(writer.write(b'reply'), writer.flush(), right.recv(5))
    print(writer.close(), left.fileno(), right.recv(1))

left, right = socket.socketpair()
with left, right:
    for mode, size in [('r+', 4), ('r', 0), ('x', -1)]:
        try:
            left.makefile(mode, size)
        except ValueError as error:
            print(str(error))
    with left.makefile('rwb', 0) as raw:
        print(isinstance(raw, socket.SocketIO), raw.mode, raw.name == left.fileno())
        print(raw.readable(), raw.writable(), raw.seekable())
        left.setblocking(False)
        print(raw.readinto(bytearray(2)))
        right.sendall(b'abc')
        target = bytearray(5)
        print(raw.readinto(target), bytes(target), raw.write(b'hi'), right.recv(2))
    print(raw.closed, raw.name, left.fileno() >= 0)
    left.setblocking(True)
    right.sendall('café\r\nnext\n'.encode())
    right.shutdown(socket.SHUT_WR)
    with left.makefile('r', encoding='utf-8') as stream:
        print(stream.readline(), stream.read())
