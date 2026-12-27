# Covers: stdlib.pickle.Pickler
# Reads: stdlib.pickle.Pickler.bin stdlib.pickle.Pickler.fast stdlib.pickle.Pickler.memo stdlib.pickle.Unpickler.memo
import io
import pickle

for fast in (0, 1):
    stream = io.BytesIO()
    writer = pickle.Pickler(stream, protocol=5)
    shared = [1, 2]
    pair = [shared, shared]
    print(writer.bin, writer.fast, writer.memo.copy())
    writer.fast = fast
    writer.dump(pair)
    snapshot = writer.memo.copy()
    print(writer.fast, len(snapshot), list(stream.getvalue()))
    if not fast:
        print(snapshot[id(pair)][0], snapshot[id(shared)][0], snapshot[id(shared)][1] is shared)
    print(writer.memo.clear(), writer.memo.copy(), len(snapshot))
    stream.seek(0)
    reader = pickle.Unpickler(stream)
    print(reader.memo.copy())
    value = reader.load()
    print(value, value[0] is value[1], reader.memo.copy())
    print(reader.memo.clear(), reader.memo.copy())

cycle = []
cycle.append(cycle)
try:
    writer.dump(cycle)
except ValueError as error:
    print(str(error).split(' at ')[0])
