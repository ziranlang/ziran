# Covers: stdlib.binascii.b2a_qp stdlib.binascii.a2b_qp
import binascii

for data in (b'', b'_', b'.\r\nend\t', b'x y\t_\x00=\xff', b'words\n\tline \n', b'A' * 74 + b'\xff!', bytes(range(256))):
    for header in (False, True):
        for quote in (False, True):
            for text in (False, True):
                encoded = binascii.b2a_qp(memoryview(data), quote, istext=text, header=header)
                decoded = binascii.a2b_qp(encoded, header=header)
                print(len(encoded), encoded[:8], encoded[-9:], decoded == data)
for text in ('=00=ff=Af', '=1x==_', 'soft=\r\nend', 'bad=\rskip\nend', '=A', '===', 'a_b=20c'):
    print(binascii.a2b_qp(data=text, header=True))
for n in range(72, 77):
    for tail in (b'\xff', b'B\r\n', b'B\nx', b' \t\n', b'.\x00'):
        print(binascii.b2a_qp(data=b'A' * n + tail)[70:])
