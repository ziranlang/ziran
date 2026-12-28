# Covers: stdlib.poplib
import poplib
import socket


class LocalMailbox(poplib.POP3):
    def _create_socket(self, timeout):
        return left


left, right = socket.socketpair()
with left, right:
    right.sendall(b'+OK ready\r\n+OK 3 140 extra\r\n+OK list\r\n1 42\r\n2 60\r\n3 38\r\n.\r\n'
                  b'+OK message\r\nSubject: sample\r\n\r\n..dot\r\n...more\n.\r\n'
                  b'+OK caps\r\nUIDL\r\nEXPIRE NEVER\r\n.\r\n-ERR missing\r\n+OK bye\r\n')
    box = LocalMailbox('local')
    print(box.getwelcome(), box.stat(), box.list(), box.retr(1))
    print(sorted(box.capa().items()))
    try:
        box.uidl(9)
    except poplib.error_proto as error:
        print(error.args)
    print(box.quit(), box.sock is None, box.file is None)
    print(right.recv(4096))
