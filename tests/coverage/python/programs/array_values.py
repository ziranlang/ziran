# Covers: stdlib.array
# Calls: stdlib.array.array.fromunicode stdlib.array.array.tounicode
from array import *

for code, items in [('q', [-2**63, 2**63 - 1]), ('Q', [2**64 - 1, 2**53 + 1]),
                    ('f', [-1.5, 2.25, 0.1]), ('d', [1.125, -0.0, 1.25])]:
    a = array(code, items)
    b = ArrayType(code, bytes(a))
    print(a, a.tolist(), b == a, b.tobytes())
text = array('w', '漢字')
text.fromunicode('a😀')
print(text, text.tounicode(), text.tolist(), text[1], text[::-1])
