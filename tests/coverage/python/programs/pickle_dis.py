# Covers: stdlib.pickle stdlib.pickletools
# Calls: stdlib.pickletools.dis
import io
import pickle
from pickletools import dis

child = [1, None, 'red']
for protocol in range(6):
    output = io.StringIO()
    packet = pickle.dumps([child, child, ('blue', False, -9)], protocol)
    print(dis(packet, out=output, indentlevel=2, annotate=24 if protocol == 4 else 0))
    print(output.getvalue(), end='')
print(dis(b'(0N.'))
stream = io.BytesIO(b'\x80\x04]\x94.h\x00.')
memo = {}
for index in range(2):
    dis(stream, memo=memo)
    print(stream.tell(), sorted(memo), memo[0].name)
for data in [b'.', b't.', b'N2.', b'h\x03.', b'p1\n.', b'(p0\n.', b'Np2\np2\n.', b'NN.', b'(NNl.']:
    out = io.StringIO()
    try:
        dis(data, out, indentlevel=0)
    except ValueError as error:
        print(error)
    print(out.getvalue().splitlines())
