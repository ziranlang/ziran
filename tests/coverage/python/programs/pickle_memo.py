# Covers: stdlib.pickle stdlib._pickle
import pickle, _pickle

for p in [3, 4, 5]:
    shared = ['x', 'y']
    items = [shared, (shared,), shared]
    shared.append(items)
    b = pickle.dumps(items, p)
    result = _pickle.loads(b)
    print(list(b), result[0] is result[2], result[1][0] is result[0], result[0][2] is result)
    d = {}
    d['loop'] = d
    other = pickle.loads(_pickle.dumps(d, p))
    print(other['loop'] is other)
    seq = [str(i) for i in range(330)]
    encoded = pickle.dumps([seq, seq[290]], p)
    decoded = pickle.loads(encoded)
    print(len(encoded), list(encoded[-10:]), decoded[0][290] is decoded[1])
