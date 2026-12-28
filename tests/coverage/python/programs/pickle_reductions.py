# Covers: stdlib.pickle stdlib.io
# Reads: stdlib.pickle.Pickler.dispatch_table
import io
import pickle


class Container:
    def __init__(self, key):
        self.key = key


def reduce_container(value):
    return list, ((value.key, 8),)


for protocol in range(6):
    child = Container('name')
    f = io.BytesIO()
    writer = pickle.Pickler(f, protocol)
    writer.dispatch_table = {Container: reduce_container}
    print(writer.dispatch_table[Container] is reduce_container)
    writer.dump([child, child])
    print(f.getvalue())
    f.seek(0)
    reader = pickle.Unpickler(f)
    result = reader.load()
    print(result, result[0] is result[1])
