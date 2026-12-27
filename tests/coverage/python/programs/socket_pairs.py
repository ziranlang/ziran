# Covers: stdlib.socket stdlib._socket stdlib.select
import socket
import _socket
import os
import select

for api in (socket, _socket):
    for kind in (api.SOCK_STREAM, api.SOCK_DGRAM, api.SOCK_SEQPACKET):
        a, b = api.socketpair(api.AF_UNIX, kind)
        print(isinstance(a, api.socket), a.family == api.AF_UNIX, a.type == kind, a.proto)
        print(a.getsockopt(api.SOL_SOCKET, api.SO_TYPE) == kind, os.get_inheritable(b.fileno()))
        print(a.getblocking(), a.gettimeout())
        b.setblocking(False)
        print(b.getblocking(), b.gettimeout() == 0.0)
        try:
            b.recv(1)
        except BlockingIOError as error:
            print(error.errno)
        print(a.send(b'abc'), a.sendall(b'def'))
        print(select.select([b], [], [], 0) == ([b], [], []))
        print(b.recv(2, api.MSG_PEEK), b.recv(5), b.recv(5))
        print(b.send(b'echo'), os.read(a.fileno(), 4))
        if kind != api.SOCK_DGRAM:
            print(a.shutdown(api.SHUT_WR), b.recv(1))
        print(a.close(), b.close(), a.fileno(), b.fileno())

left, right = socket.socketpair()
with left, right, left.dup() as alias:
    print(alias.get_inheritable())
    left.close()
    print(alias.send(b'alias'), right.recv(5))
    fd = right.detach()
    print(right.fileno(), os.get_inheritable(fd))
    socket.close(fd)
