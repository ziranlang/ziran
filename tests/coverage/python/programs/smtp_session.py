# Covers: stdlib.smtplib
import smtplib
import socket

left, right = socket.socketpair()
with left, right:
    client = smtplib.LMTP(local_hostname='sender.example')
    client.sock = left
    right.sendall(b'250-local\r\n250-SIZE 1024\r\n250-8BITMIME\r\n250 SMTPUTF8\r\n'
                  b'250 sender\r\n250 accepted\r\n550 no such user\r\n354 data\r\n250 delivered\r\n221 bye\r\n')
    print(client.sendmail('Sender <a@example.org>', ['b@example.org', 'bad@example.org'],
                          'Subject: update\n\n.first\r..second\nlast', ['BODY=8BITMIME']))
    print(client.ehlo_resp, sorted(client.esmtp_features.items()), client.has_extn('Size'))
    print(client.quit(), client.sock is None, client.does_esmtp)
    print(right.recv(4096))
