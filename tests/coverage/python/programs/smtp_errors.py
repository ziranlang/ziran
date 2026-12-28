# Covers: stdlib.smtplib
import smtplib
import socket

for reply in (b'550 sender\r\n250 reset\r\n', b'250 ok\r\n550 recipient\r\n250 reset\r\n',
              b'250 ok\r\n250 ok\r\n554 no data\r\n', b'421 closing\r\n'):
    left, right = socket.socketpair()
    with left, right:
        client = smtplib.SMTP(local_hostname='local.example')
        client.sock = left
        right.sendall(b'250-local\r\n250-AUTH=PLAIN\r\n250 AUTH LOGIN\r\n' + reply)
        right.shutdown(socket.SHUT_WR)
        try:
            client.sendmail('a@example.org', 'b@example.org', b'body')
        except smtplib.SMTPRecipientsRefused as error:
            print(type(error).__name__, error.recipients)
        except smtplib.SMTPResponseException as error:
            print(type(error).__name__, error.smtp_code, error.smtp_error, error.args)
        print(client.esmtp_features, client.sock is None)
        client.close()
        print(right.recv(2048))
for line in (b'bad response\r\n', b'250-one\r\n250 two\r\n', b'X' * 8193, b''):
    left, right = socket.socketpair()
    with left, right:
        client = smtplib.SMTP(local_hostname='local.example')
        client.sock = left
        right.sendall(line)
        right.shutdown(socket.SHUT_WR)
        try:
            print(client.getreply())
        except smtplib.SMTPException as error:
            print(type(error).__name__, error.args)
        client.close()
try:
    client.putcmd('noop', 'a\r\nquit')
except ValueError as error:
    print(str(error))
