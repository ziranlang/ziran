# Covers: stdlib.socketserver
import socket
import socketserver


class Request(socketserver.BaseRequestHandler):
    def setup(self):
        events.append('setup')

    def handle(self):
        events.append('handle')
        raise ValueError('bad request')

    def finish(self):
        events.append('finish')


class Server(socketserver.UnixStreamServer):
    timeout = 0

    def verify_request(self, request, address):
        events.append('verify')
        return self.allow

    def handle_error(self, request, address):
        events.append('error')

    def handle_timeout(self):
        events.append('timeout')
        return 'idle'

    def close_request(self, request):
        super().close_request(request)
        events.append(request.fileno())


events = []
with Server(b'', Request) as server:
    print(server.handle_request(), events)
    for server.allow in (False, True):
        with socket.socket(socket.AF_UNIX) as client:
            client.connect(server.server_address)
            print(server.handle_request(), client.recv(1), events)
    print(server.handle_request(), events)
