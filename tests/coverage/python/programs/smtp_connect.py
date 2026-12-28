# Covers: stdlib.smtplib
import smtplib
import socket


class LocalSMTP(smtplib.SMTP):
    def _get_socket(self, host, port, timeout):
        print(host, port, self.source_address)
        return left


for greeting in (b'220 ready\r\n', b'554 unavailable\r\n'):
    left, right = socket.socketpair()
    with left, right:
        right.sendall(greeting + b'250-local\r\n250 SMTPUTF8\r\n250 ok\r\n250 reset\r\n221 byebye\r\n')
        right.shutdown(socket.SHUT_WR)
        try:
            with LocalSMTP('local:2525', local_hostname='sender.example') as client:
                print(client.ehlo())
                print(client.mail('ñ@example.org', ['SMTPUTF8']), client.command_encoding)
                print(client.rset(), client.command_encoding)
            print(right.recv(4096))
        except smtplib.SMTPConnectError as error:
            print(error.smtp_code, error.smtp_error, left.fileno())
