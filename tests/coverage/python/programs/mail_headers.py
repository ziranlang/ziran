# Covers: stdlib.email
from email.header import decode_header
from email.errors import HeaderParseError, MessageParseError, MessageError
from email import base64mime, quoprimime


for text in ('plain café', '=?utf-8?x?abc?=', '  =?UTF-8?Q?one_two?=\t=?utf-8?b?Mw?=',
             'a\r\n  b =?iso-8859-1?Q?caf=E9?=\r\n =?UTF-8?B?4piD?= !',
             '=?us-ascii?q?=5F_=3D=zz?= =?us-ascii?Q?_end?=',
             '€\\☀😀 =?utf-8?b?AAAA?= café', '=?a?Q??= =?b?q??=',
             '=?utf-8?B?A?=', '=?utf-8?q?not-closed'):
    try:
        print(decode_header(text))
    except HeaderParseError as error:
        print(str(error), isinstance(error, MessageParseError), isinstance(error, MessageError))
for codec in (base64mime, quoprimime):
    for payload in (b'', b'Hi there!_?=/', 'Asunción ☀'.encode(), bytes(range(256))):
        word = codec.header_encode(payload, 'UTF-8')
        print(codec.header_length(payload), word, decode_header(word))
print(base64mime.header_encode('café'), base64mime.header_encode('☀', 'utf-8'))
