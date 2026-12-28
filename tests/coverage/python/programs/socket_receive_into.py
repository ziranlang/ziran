# Covers: stdlib._socket stdlib.socket builtin.memoryview
import _socket
import socket


for api in (socket, _socket):
    left, right = api.socketpair()
    try:
        left.setblocking(False)
        buf = bytearray(b'........')
        try:
            left.recv_into(buf)
        except BlockingIOError as error:
            print(error.errno, bytes(buf))
        right.sendall(b'abcdefgh')
        for dest, size in ((b'abc', 0), (memoryview(buf)[::2], 0), (buf, -1), (buf, 9)):
            try:
                left.recv_into(dest, size)
            except (ValueError, TypeError) as error:
                print(type(error).__name__, str(error))
        print(left.recv_into(bytearray()), left.recv_into(buf, 3, api.MSG_PEEK), bytes(buf))
        with memoryview(buf)[2:6] as part:
            print(left.recv_into(part), bytes(buf))
        with memoryview(buf).cast('H') as words:
            print(left.recv_into(words, nbytes=3), bytes(buf))
        right.shutdown(api.SHUT_WR)
        print(left.recv_into(buf), bytes(buf), left.recv_into(buf))
        fresh = bytearray(4)
        print(left.recv_into(fresh))
        fresh.append(42)
        print(bytes(fresh))
    finally:
        left.close()
        right.close()
