# Covers: stdlib.pickle stdlib._pickle stdlib.io
# Calls: stdlib.pickle.Pickler stdlib.pickle.dump stdlib.pickle.load
import pickle, _pickle, io

stream = io.BytesIO()
shared = [1, 2]
writer = pickle.Pickler(stream, protocol=4)
print(writer.dump(shared), writer.dump(shared), writer.clear_memo(), writer.dump(shared))
print(list(stream.getvalue()))
stream.seek(0)
reader = _pickle.Unpickler(stream)
a, b, c = reader.load(), reader.load(), reader.load()
print(a, b, c, a is b, b is c, stream.tell())
stream = io.BytesIO()
for obj in [1, [2, 3], {'a': 'b'}]:
    pickle.dump(obj, stream, protocol=5)
stream.seek(0)
for i in range(3):
    print(_pickle.load(stream), stream.tell())
try:
    pickle.load(stream)
except EOFError as error:
    print(str(error))
