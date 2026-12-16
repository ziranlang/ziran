"""A single loopback WebSocket echo connection for the SDK example."""
import base64
from contextlib import contextmanager
from hashlib import sha1
from http.server import BaseHTTPRequestHandler, HTTPServer
from threading import Thread


class Echo(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *args):
        pass

    def do_GET(self):
        key = self.headers.get('Sec-WebSocket-Key', '')
        if (self.path != '/echo' or self.headers.get('Upgrade', '').lower() != 'websocket'
                or self.headers.get('Sec-WebSocket-Version') != '13'
                or len(base64.b64decode(key, validate=True)) != 16):
            self.send_error(400)
            return
        digest = sha1((key + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').encode('ascii'))
        self.send_response(101)
        self.send_header('Upgrade', 'websocket')
        self.send_header('Connection', 'Upgrade')
        self.send_header('Sec-WebSocket-Accept', base64.b64encode(digest.digest()).decode('ascii'))
        self.end_headers()
        self.close_connection = True
        # This example sends short, final, masked text/binary frames and a close.
        for _ in range(4):
            header = self.rfile.read(2)
            if not header:
                return
            opcode, size = header
            if opcode not in (0x81, 0x82, 0x88) or not 128 <= size <= 253:
                raise ValueError('unexpected frame header')
            mask = self.rfile.read(4)
            payload = self.rfile.read(size - 128)
            if len(mask) != 4 or len(payload) != size - 128:
                raise ValueError('truncated frame')
            clear = bytes(byte ^ mask[i % 4] for i, byte in enumerate(payload))
            self.wfile.write(bytes((opcode, len(clear))) + clear)
            if opcode == 0x88:
                return


class Server(HTTPServer):
    def get_request(self):
        connection, address = super().get_request()
        connection.settimeout(6)
        return connection, address


@contextmanager
def websocket_peer(env):
    with Server(('127.0.0.1', 0), Echo) as server:
        env['ZX_EXAMPLE_WS_URL'] = f'ws://127.0.0.1:{server.server_port}/echo'
        thread = Thread(target=server.serve_forever, args=(0.05,))
        thread.start()
        try:
            yield
        finally:
            server.shutdown()
            thread.join()
            del env['ZX_EXAMPLE_WS_URL']
