# Covers: stdlib.asyncio.SelectorEventLoop stdlib.asyncio.get_running_loop stdlib.socket
import asyncio
import socket


class EmbeddedLoop(asyncio.SelectorEventLoop):
    # The outer loop resumes coroutines. Dispatch the selector only after
    # each producer has made the descriptor readable.
    def create_future(self):
        return asyncio.get_running_loop().create_future()

    def dispatch(self):
        self.call_soon(lambda: None)
        self._run_once()


async def main():
    loop = EmbeddedLoop()
    outer = asyncio.get_running_loop()
    try:
        with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as receiver, \
                socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as sender:
            receiver.bind('')
            sender.bind('')
            receiver.setblocking(False)
            sender.setblocking(False)

            def produce(data):
                sender.sendto(data, receiver.getsockname())
                loop.dispatch()

            outer.call_soon(produce, b'queued')
            data, address = await loop.sock_recvfrom(receiver, 4)
            print(data, address == sender.getsockname(), loop.remove_reader(receiver.fileno()))
            dest = bytearray(b'....')
            outer.call_soon(produce, b'ab')
            count, address = await loop.sock_recvfrom_into(receiver, dest)
            print(count, bytes(dest), address == sender.getsockname(), loop.remove_reader(receiver.fileno()))
            for replace in (False, True):
                pending = asyncio.create_task(loop.sock_recvfrom(receiver, 1))
                await asyncio.sleep(0)
                if replace:
                    loop.add_reader(receiver.fileno(), print, 'replacement')
                pending.cancel()
                try:
                    await pending
                except asyncio.CancelledError:
                    print('cancelled', loop.remove_reader(receiver.fileno()))
        with socket.socket(socket.AF_UNIX) as server, socket.socket(socket.AF_UNIX) as client:
            server.bind('')
            server.listen(1)
            server.setblocking(False)

            def connect():
                client.connect(server.getsockname())
                loop.dispatch()

            outer.call_soon(connect)
            peer, addr = await loop.sock_accept(server)
            with peer:
                print(repr(addr), peer.getblocking(), loop.remove_reader(server.fileno()))
                client.send(b'accepted')
                print(peer.recv(8))
    finally:
        loop.close()


asyncio.run(main())
