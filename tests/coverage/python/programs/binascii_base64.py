# Covers: stdlib.binascii.a2b_base64 stdlib.binascii.b2a_base64 stdlib.binascii.Error
import base64
import binascii

for data in (b'', b'Z', b'xy', b'xyz', bytearray(b'\xfb\xff\x00\x01'), memoryview(b'abcdef')):
    line = binascii.b2a_base64(data)
    plain = binascii.b2a_base64(data, newline=False)
    print(line, plain, binascii.a2b_base64(line), binascii.a2b_base64(plain, strict_mode=True))
for text in ('T Q==', 'TQ===', 'TQ==junk', 'TQ', '=ABC', 'A=BCD', 'TQ=A=', 'ABCDE', '====', 'abcd=', '/+8='):
    for strict in (False, True):
        try:
            print(binascii.a2b_base64(text, strict_mode=strict))
        except binascii.Error as error:
            print(isinstance(error, ValueError), str(error))
try:
    binascii.a2b_base64('á')
except ValueError as error:
    print(str(error))
try:
    base64.b64decode('YQ==!', validate=True)
except binascii.Error as error:
    print(type(error) is binascii.Error, str(error))
