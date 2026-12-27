# Covers: stdlib.pickle.BINSTRING stdlib.pickle.EMPTY_LIST stdlib.pickle.FALSE stdlib.pickle.FLOAT stdlib.pickle.GET stdlib.pickle.INT stdlib.pickle.LONG stdlib.pickle.PUT stdlib.pickle.SHORT_BINSTRING stdlib.pickle.STOP stdlib.pickle.STRING stdlib.pickle.TRUE stdlib.pickle.TUPLE2 stdlib.pickle.UNICODE
import pickle as p
import pickletools
import io

for wire in (p.INT + b'-123\n', p.TRUE, p.FALSE, p.LONG + b'12345678901234567890L\n',
             p.FLOAT + b'1.25e-2\n', p.STRING + b"'a\\n\\x21'\n", p.UNICODE + b'caf\xe9\\u2603\\U0001f40d\n',
             p.BINSTRING + b'\x03\0\0\0abc', p.SHORT_BINSTRING + b'\x02xy',
             p.EMPTY_LIST + p.PUT + b'14\n' + p.GET + b'14\n' + p.TUPLE2):
    wire += p.STOP
    stream = io.BytesIO(wire + wire)
    print([(op.name, op.proto, arg, pos) for op, arg, pos in pickletools.genops(stream)])
    print(p.loads(wire), p.load(stream), stream.tell())
for wire in (p.INT + b'42', p.UNICODE + b'x', p.STRING + b"'x'", p.FLOAT + b'1.5'):
    try:
        list(pickletools.genops(wire))
    except ValueError as error:
        print(str(error))
