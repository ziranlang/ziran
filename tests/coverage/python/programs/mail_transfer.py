# Covers: stdlib.email
from email import base64mime as b, quoprimime as q


for data in (b'', b'ab', b'a' * 58, bytes(range(256))):
    for width in (8, 13, 76):
        body = b.body_encode(data, width, '\r\n')
        print(repr(body), b.decode(body) == data, b.body_decode(body.encode()) == data)
print(b.decodestring('YWI='))
print([n for n in range(256) if not q.header_check(n)])
print([n for n in range(256) if not q.body_check(n)])
print(q.body_length(bytes(range(256))), q.quote('é'), q.unquote('=fF'))
print(q.header_decode('A_B=3D=5f=GG=3=E9'))
for width in (3, 4, 5, 9, 76):
    for text in ('', 'a b ', 'abc  \n\t', 'a=b=c\r\n\r\nend ', 'ñ\t=á:\ré  ',
                 'abc\x0b\x0c\x85\x00\n', 'ab' * 38 + 'x'):
        try:
            encoded = q.body_encode(text, width, '\r\n')
            print(repr(encoded), repr(q.body_decode(encoded)))
        except ValueError as error:
            print(str(error))
for text in ('a=b=zz=4X==3D', 'abc= \nxyz=\r\n', ' \t\n\na=20\t', '=0D=0a='):
    print(repr(q.decode(text, '\r\n')), repr(q.decodestring(text)))
