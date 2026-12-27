# Covers: stdlib.pickletools.optimize stdlib.pickletools.genops stdlib.pickle.loads
import pickle
import pickletools

for wire in (b'(lp8\nI42\na.', b'(lp3\ng3\na.', b']q\x09h\x09a.',
             b'\x80\x02]r\x01\x02\x00\x00j\x01\x02\x00\x00a.',
             b'\x80\x04N\x94.', b'\x80\x05]Na.'):
    smaller = pickletools.optimize(wire)
    print(list(smaller), [(op.name, arg, pos) for op, arg, pos in pickletools.genops(smaller)])
    result = pickle.loads(smaller)
    print(result is None or result[0] is result)

for protocol in (3, 4, 5):
    shared = ['value']
    record = [[], shared, shared, (1, 2)]
    wire = pickle.dumps(record, protocol)
    smaller = pickletools.optimize(wire)
    restored = pickle.loads(smaller)
    print(list(smaller), restored == record, restored[1] is restored[2])
    print(pickletools.optimize(smaller) == smaller)

for wire in (b'?', b'N', b'\x80\x06N.', b'h\x03.'):
    try:
        print(pickletools.optimize(wire))
    except (ValueError, TypeError) as error:
        print(type(error).__name__, str(error))
