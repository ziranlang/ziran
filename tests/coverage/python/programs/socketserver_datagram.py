# Covers: stdlib.socketserver
import socket
import socketserver


class Reply(socketserver.DatagramRequestHandler):
    def handle(self):
        print(self.packet, self.client_address == peer, self.socket is self.server.socket)
        print(self.wfile.write(self.rfile.readline().upper()), self.rfile.read())


with socketserver.UnixDatagramServer(b'', Reply) as server:
    server.max_packet_size = 9
    with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as client:
        client.bind(b'')
        peer = client.getsockname()
        for data in (b'abc\nnext', b'0123456789abcdef', b'z'):
            client.sendto(data, server.server_address)
            print(server.handle_request())
            reply, addr = client.recvfrom(20)
            print(reply, addr == server.server_address, server.fileno() >= 0)
print(server.fileno())
