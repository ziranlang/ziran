# Covers: stdlib.asyncio.BaseProtocol stdlib.asyncio.Protocol stdlib.asyncio.BufferedProtocol stdlib.asyncio.DatagramProtocol stdlib.asyncio.SubprocessProtocol
# Calls: stdlib.asyncio.BaseProtocol.connection_made stdlib.asyncio.BaseProtocol.pause_writing stdlib.asyncio.BaseProtocol.resume_writing stdlib.asyncio.BaseProtocol.connection_lost stdlib.asyncio.Protocol.connection_made stdlib.asyncio.Protocol.pause_writing stdlib.asyncio.Protocol.resume_writing stdlib.asyncio.Protocol.connection_lost stdlib.asyncio.Protocol.data_received stdlib.asyncio.Protocol.eof_received stdlib.asyncio.BufferedProtocol.connection_made stdlib.asyncio.BufferedProtocol.pause_writing stdlib.asyncio.BufferedProtocol.resume_writing stdlib.asyncio.BufferedProtocol.connection_lost stdlib.asyncio.BufferedProtocol.get_buffer stdlib.asyncio.BufferedProtocol.buffer_updated stdlib.asyncio.BufferedProtocol.eof_received stdlib.asyncio.DatagramProtocol.connection_made stdlib.asyncio.DatagramProtocol.pause_writing stdlib.asyncio.DatagramProtocol.resume_writing stdlib.asyncio.DatagramProtocol.connection_lost stdlib.asyncio.DatagramProtocol.datagram_received stdlib.asyncio.DatagramProtocol.error_received stdlib.asyncio.SubprocessProtocol.connection_made stdlib.asyncio.SubprocessProtocol.pause_writing stdlib.asyncio.SubprocessProtocol.resume_writing stdlib.asyncio.SubprocessProtocol.connection_lost stdlib.asyncio.SubprocessProtocol.pipe_data_received stdlib.asyncio.SubprocessProtocol.pipe_connection_lost stdlib.asyncio.SubprocessProtocol.process_exited
import asyncio


class Lines(asyncio.Protocol):
    def __init__(self):
        self.received = bytearray()

    def data_received(self, data):
        self.received.extend(data)

    def eof_received(self):
        return bool(self.received)


channel = object()
for protocol in (asyncio.BaseProtocol(), asyncio.Protocol(), asyncio.BufferedProtocol(),
                 asyncio.DatagramProtocol(), asyncio.SubprocessProtocol(), Lines()):
    print(type(protocol).__name__, isinstance(protocol, asyncio.BaseProtocol))
    print(protocol.connection_made(channel), protocol.pause_writing(), protocol.resume_writing())
    if isinstance(protocol, asyncio.Protocol):
        print(protocol.data_received(b'ab'), protocol.data_received(b'cd'), protocol.eof_received())
        if isinstance(protocol, Lines):
            print(bytes(protocol.received))
    elif isinstance(protocol, asyncio.BufferedProtocol):
        print(protocol.get_buffer(64), protocol.buffer_updated(0), protocol.eof_received())
    elif isinstance(protocol, asyncio.DatagramProtocol):
        print(protocol.datagram_received(b'packet', ('127.0.0.1', 80)), protocol.error_received(OSError()))
    elif isinstance(protocol, asyncio.SubprocessProtocol):
        print(protocol.pipe_data_received(1, b'output'), protocol.pipe_connection_lost(1, None))
        print(protocol.process_exited())
    print(protocol.connection_lost(None))
