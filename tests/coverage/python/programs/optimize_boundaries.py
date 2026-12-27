# Covers: stdlib.pickletools.optimize stdlib.pickletools.genops stdlib.pickle.loads
import pickletools
import pickle

for protocol in (3, 4, 5):
    records = [[x] for x in range(260)]
    packed = pickle.dumps([records, records], protocol)
    result = pickletools.optimize(packed)
    decoded = pickle.loads(result)
    print(protocol, len(packed), len(result), result[-12:].hex(), decoded[0] is decoded[1])
    packed = pickle.dumps(records + records, protocol)
    result = pickletools.optimize(packed)
    decoded = pickle.loads(result)
    print(protocol, len(packed), len(result), result[-22:].hex(), decoded[259] is decoded[519])

for n in (65529, 65530, 65531, 65532, 65536, 65537):
    value = b'x' * n
    packed = pickle.dumps([value, value], 5)
    result = pickletools.optimize(packed)
    decoded = pickle.loads(result)
    print([(op.name, pos) for op, arg, pos in pickletools.genops(result)])
    print(n, len(result), result[:17].hex(), result[-19:].hex(), decoded[0] is decoded[1])
