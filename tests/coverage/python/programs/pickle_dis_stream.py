# Covers: stdlib.pickletools
import io
import pickletools

class Reader:
    def __init__(self, data):
        self.file = io.BytesIO(data)

    def read(self, n):
        return self.file.read(n)

    def readline(self):
        return self.file.readline()


packet = b'(N\x88K\x03t.'
print([(op.name, arg, pos) for op, arg, pos in pickletools.genops(Reader(packet))])
pickletools.dis(Reader(packet))
for data in [b'(N(I42\ntt.', b'\x80\x05\x97\x98.', b'](K\x02K\x04e.', b'\x80\x05\x8c\x04test\x94.', b'\x80\x04\x8f(K\x05\x90.', b'\x80\x04(\x88\x89\x91.', b'U\x02hi.', b'Np1\ng1\n0.']:
    out = io.StringIO()
    memo = {}
    pickletools.dis(data, out, memo, annotate=14)
    print(out.getvalue(), sorted(memo))
