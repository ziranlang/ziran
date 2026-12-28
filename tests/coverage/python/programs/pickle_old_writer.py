# Covers: stdlib.pickle
import pickle
import io

for protocol in range(3):
    for obj in [(-2**31, 2**31-1, 2**31, 2**40, -2**55), (0.0, 1., -0., 1e25, 1e-5, 1.125),
                [True, False, None], 'a\\\x00\t\n\r\x1aä👋\u2028\xff', (), [], {}, {'a': [1, 2], 'b': (1, 2, 3)}]:
        data = pickle.dumps(obj, protocol)
        print(data, pickle.loads(data) == obj)
    x = []
    value = (x,)
    x.append(value)
    data = pickle.dumps(value, protocol)
    result = pickle.loads(data)
    print(data, result[0][0] is result)
for key in ['ascii', 123, 'ä']:
    stream = io.BytesIO()
    writer = pickle.Pickler(stream, 0)
    writer.persistent_id = lambda v: key
    try:
        writer.dump([])
        print(stream.getvalue())
    except pickle.PicklingError as e:
        print(e)
