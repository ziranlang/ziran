# Covers: stdlib.array.array
# Reads: stdlib.array.array.itemsize stdlib.array.array.typecode
import array

for code in 'bBhHiIlLqQfd':
    values = array.array(code, [0, 1, 2, 3])
    print(values.typecode, values.itemsize, len(values.tobytes()), values.tolist())
