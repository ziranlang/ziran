# Covers: stdlib.quopri stdlib.quopri.decodestring stdlib.quopri.encodestring
import quopri

print(quopri.__name__, quopri.__all__)
for s in [b'', b'plain', b'a b_c=3\t ', b'\x00\xff\x80\n', b'.\n...\n', b'_\r\n =\t\n']:
    for header in [False, True]:
        for tabs in [False, True]:
            data = quopri.encodestring(s, quotetabs=tabs, header=header)
            print(data, quopri.decodestring(data, header=header))
