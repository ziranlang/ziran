# Covers: stdlib.array.ArrayType.append stdlib.array.ArrayType.byteswap stdlib.array.ArrayType.clear stdlib.array.ArrayType.count stdlib.array.ArrayType.extend stdlib.array.ArrayType.frombytes stdlib.array.ArrayType.fromfile stdlib.array.ArrayType.fromlist stdlib.array.ArrayType.fromunicode stdlib.array.ArrayType.index stdlib.array.ArrayType.insert stdlib.array.ArrayType.itemsize stdlib.array.ArrayType.pop stdlib.array.ArrayType.remove stdlib.array.ArrayType.reverse stdlib.array.ArrayType.tobytes stdlib.array.ArrayType.tofile stdlib.array.ArrayType.tolist stdlib.array.ArrayType.tounicode stdlib.array.ArrayType.typecode
import array
import io

values = array.array('h', [4, -2, 12])
print(array.ArrayType is array.array)
print(array.ArrayType.typecode.__get__(values), array.ArrayType.itemsize.__get__(values))
print(array.ArrayType.append(values, 4), array.ArrayType.extend(values, [5, 7]))
print(array.ArrayType.insert(values, -1, 42), array.ArrayType.tolist(values))
print(array.ArrayType.count(values, 4), array.ArrayType.index(values, 4, 1))
print(array.ArrayType.pop(values, 2), array.ArrayType.remove(values, 4))
print(array.ArrayType.reverse(values), array.ArrayType.tolist(values))
print(array.ArrayType.byteswap(values), array.ArrayType.tobytes(values))
array.ArrayType.byteswap(values)
stream = io.BytesIO()
print(array.ArrayType.tofile(values, stream), stream.tell())
stream.seek(0)
target = array.ArrayType('h')
print(array.ArrayType.fromfile(target, stream, len(values)), array.ArrayType.tolist(target))
print(array.ArrayType.clear(target), len(target))
print(array.ArrayType.frombytes(target, stream.getvalue()), target)
print(array.ArrayType.fromlist(target, [1, 2]), target)
chars = array.ArrayType('w')
print(array.ArrayType.fromunicode(chars, 'abc🌱'), array.ArrayType.tounicode(chars))
for method, args in [(array.ArrayType.append, ()), (array.ArrayType.pop, ([],)),
                     (array.ArrayType.reverse, (None,))]:
    try:
        method(*args)
    except TypeError as error:
        print(str(error))
for attr in (array.ArrayType.itemsize, array.ArrayType.typecode):
    print(attr.__get__(None, array.ArrayType) is attr)
    for args in ((), (None,), ([],), (values, None, 1)):
        try:
            attr.__get__(*args)
        except TypeError as error:
            print(str(error))
