# Covers: stdlib.io.IncrementalNewlineDecoder
# Calls: stdlib.io.IncrementalNewlineDecoder.decode stdlib.io.IncrementalNewlineDecoder.getstate stdlib.io.IncrementalNewlineDecoder.reset stdlib.io.IncrementalNewlineDecoder.setstate
import io


class Decoder:
    def __init__(self):
        self.reset()

    def decode(self, data, final):
        self.count += len(data)
        return data.decode('ascii')

    def getstate(self):
        return b'', self.count

    def setstate(self, state):
        self.count = state[1]

    def reset(self):
        self.count = 0


for translate in (True, False):
    dec = io.IncrementalNewlineDecoder(None, translate)
    print(dec.getstate(), repr(dec.newlines))
    print(repr(dec.decode('a\r')), dec.getstate(), repr(dec.newlines))
    saved = dec.getstate()
    for part in ('', '\nb\r\nc', 'd\rX\r', '\n\n'):
        print(repr(dec.decode(part)), dec.getstate(), repr(dec.newlines))
    print(dec.reset(), repr(dec.newlines), dec.getstate())
    print(dec.setstate(saved), repr(dec.decode('z\r', True)), repr(dec.newlines))
    print(repr(dec.decode('x\r')), repr(dec.decode('', True)), dec.getstate())
wrapped = Decoder()
dec = io.IncrementalNewlineDecoder(wrapped, True)
print(repr(dec.decode(b'ab\r')), dec.getstate())
print(dec.setstate((b'', 15)), wrapped.count, repr(dec.decode(b'\nc', True)))
print(dec.getstate(), repr(dec.newlines), dec.reset(), wrapped.count)
