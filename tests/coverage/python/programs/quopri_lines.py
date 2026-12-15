# Covers: stdlib.quopri
from quopri import encodestring, decodestring

for n in [71, 72, 73, 74, 75, 76, 77, 152]:
    for suffix in [b'X', b'=\r\n', b'\xffabc', b'_.\n', b' \n', b'\t', b'\r\nNEXT\n']:
        raw = b'A' * n + suffix
        data = encodestring(raw)
        print([len(line) for line in data.splitlines()], data[-11:], decodestring(data) == raw)
