# Covers: stdlib.poplib
import poplib
import socket


class LocalMailbox(poplib.POP3):
    def _create_socket(self, timeout):
        return left


for response in (b'+OK 1\r\n', b'+OK wrong 8\r\n', b'-ERR no\r\n', b'x' * 2049, b''):
    left, right = socket.socketpair()
    with left, right:
        right.sendall(b'+OK welcome\r\n' + response)
        right.shutdown(socket.SHUT_WR)
        client = LocalMailbox('local')
        try:
            client.stat()
        except poplib.error_proto as error:
            print(type(error).__name__, error.args)
        finally:
            client.close()
            client.close()
        print(right.recv(32))
