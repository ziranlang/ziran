# Covers: stdlib.quopri
from quopri import decodestring, encodestring

for s in [b'=', b'==', b'===', b'=abc', b'=a=3d', b'==41', b'bad=xy_==', b'=\r',
          b'abc=\r123\nend', b'abc=\nend', b'._=5f=20_', 'ascii=21', b'=0', b'=\t \r\n']:
    print(decodestring(s), decodestring(s, header=True))
for op, value in [(encodestring, 'str'), (decodestring, 123), (decodestring, 'π')]:
    try:
        op(value)
    except (TypeError, ValueError) as e:
        print(type(e).__name__, str(e))
