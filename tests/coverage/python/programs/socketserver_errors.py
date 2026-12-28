# Covers: stdlib.socketserver
import errno
import socket
import socketserver


events = []


class Broken(socketserver.BaseRequestHandler):
    def setup(self):
        events.append('setup')
        if not self.server.ready:
            raise RuntimeError('setup')

    def handle(self):
        events.append('handle')
        raise KeyboardInterrupt

    def finish(self):
        events.append('finish')


class Server(socketserver.UnixStreamServer):
    def handle_error(self, request, address):
        events.append('error')

    def server_close(self):
        super().server_close()
        events.append(('closed', self.fileno()))


with Server(b'', Broken) as server:
    try:
        Server(server.server_address, Broken)
    except OSError as exc:
        print(exc.errno == errno.EADDRINUSE, events)
    for ready in (False, True):
        server.ready = ready
        with socket.socket(socket.AF_UNIX) as client:
            client.connect(server.server_address)
            try:
                server.handle_request()
            except KeyboardInterrupt:
                events.append('interrupted')
            print(client.recv(1), events)
print(events)
