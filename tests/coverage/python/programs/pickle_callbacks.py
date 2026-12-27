# Covers: stdlib.pickle
# Calls: stdlib.pickle.Pickler.clear_memo stdlib.pickle.Pickler.dump stdlib.pickle.Pickler.persistent_id stdlib.pickle.Unpickler stdlib.pickle.Unpickler.load stdlib.pickle.Unpickler.persistent_load
import io
import pickle

for protocol in (3, 4, 5):
    stream = io.BytesIO()
    writer = pickle.Pickler(stream, protocol=protocol)
    reader = pickle.Unpickler(stream)
    print(writer.persistent_id('record'))
    try:
        reader.persistent_load('unknown')
    except pickle.UnpicklingError as error:
        print(str(error))
    record = [12, 5, 12]
    writer.persistent_id = lambda x: 'key' if x == 12 else None
    reader.persistent_load = lambda key: ('record', key)
    print(writer.dump(record), writer.dump(record), writer.clear_memo(), writer.dump(record))
    print(list(stream.getvalue()))
    stream.seek(0)
    a, b, c = reader.load(), reader.load(), reader.load()
    print(a, a is b, a == c, a is c, stream.tell())

reader = pickle.Unpickler(io.BytesIO(b'Pkey:4\n.'))
reader.persistent_load = lambda key: key.split(':')
print(reader.load())
