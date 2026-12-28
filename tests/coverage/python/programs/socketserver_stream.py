# Covers: stdlib.socketserver
import socket
import socketserver


class Lines(socketserver.StreamRequestHandler):
    def handle(self):
        print(self.request is self.connection, self.client_address == peer)
        print(self.wfile.writable(), self.wfile.fileno() == self.request.fileno())
        print(self.wfile.write(self.rfile.readline().upper()))
        print(self.wfile.write(bytearray(self.rfile.read()[::-1])))

    def finish(self):
        super().finish()
        print(self.rfile.closed, self.wfile.closed)


class Buffered(Lines):
    rbufsize = 4
    wbufsize = 16


for handler in (Lines, Buffered):
    with socketserver.UnixStreamServer(b'', handler, bind_and_activate=False) as server:
        server.server_bind()
        server.server_activate()
        print(server.fileno() == server.socket.fileno(), server.server_address.startswith(b'\0'))
        with socket.socket(socket.AF_UNIX) as client:
            client.bind(b'')
            peer = client.getsockname()
            client.connect(server.server_address)
            client.sendall(b'first line\nsecond')
            client.shutdown(socket.SHUT_WR)
            print(server.handle_request())
            with client.makefile('rb') as reply:
                print(reply.read())
    print(server.fileno())
