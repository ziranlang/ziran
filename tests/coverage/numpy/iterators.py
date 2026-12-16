"""Pinned NumPy iterator observations for one Linux/Chromium image."""
import itertools
import numpy as np

cursor = np.ndindex(2, 2)
print(iter(cursor) is cursor)
print(next(cursor))
print(next(cursor))
print(next(cursor))
print(next(cursor))
print(next(cursor, "end"))
print(next(cursor, "end"))

cursor = np.ndindex()
print(next(cursor))
print(next(cursor, "end"))
cursor = np.ndindex(2, 0, 3)
print(next(cursor, "end"))
cursor = np.ndindex(1000000, 2)
print(next(cursor))
print(next(cursor))

parent = np.array([1, 2], dtype="int16")
cursor = np.ndenumerate(parent)
print(iter(cursor) is cursor)
pair = next(cursor)
print(pair[0])
print(int(pair[1]))
parent[1] = 9
pair = next(cursor)
print(pair[0])
print(int(pair[1]))
print(next(cursor, "end"))

cursor = np.nditer(parent)
print(iter(cursor) is cursor)
value = next(cursor)
print(value.ndim)
print(value.shape)
print(value.dtype.name)
print(value.flags.writeable)
print(value.flags.owndata)
print(value.base is cursor)
parent[0] = 7
print(value.item())
try:
    value.fill(99)
except ValueError as error:
    print(type(error).__name__)
    print(str(error))
print(parent.tolist())
print(next(cursor).item())
print(next(cursor, "end"))
print(next(cursor, "end"))

cursor = np.nditer([parent, np.array(4)])
pair = next(cursor)
print(pair[0].item())
print(pair[1].item())

source = itertools.count(3, 2)
print(np.fromiter(source, "int32", 3).tolist())
print(next(source))
print(np.fromiter(source, "int32", 0).tolist())
print(next(source))
print(np.fromiter(source, "int32", -2).tolist())
print(next(source))

source = np.ndindex(2, 3)
print(np.fromiter(source, "object", 2).tolist())
print(next(source))

try:
    np.fromiter([1, 2], "int32", 3)
except ValueError as error:
    print(type(error).__name__)
    print(str(error))

matrix = np.array([[1, 2], [3, 4]])
for order in ["C", "F", "A", "K"]:
    cursor = np.nditer(matrix, order=order)
    values = []
    for value in cursor:
        values.append(value.item())
    print(values)

parent = np.array([1, 2], dtype="int16")
cursor = np.nditer(parent, op_flags=["readwrite"])
value = next(cursor)
value.fill(9)
print(parent.tolist())
print(value.flags.writeable)
print(value.flags.owndata)

cursor = np.nditer(matrix, flags=["multi_index", "c_index"], order="F")
print(cursor.finished)
print(cursor.multi_index)
print(cursor.index)
print(next(cursor).item())
print(next(cursor).item())
print(cursor.multi_index)
print(cursor.index)
print(cursor.iterindex)
cursor.reset()
print(next(cursor).item())
cursor.close()
print(next(cursor, "end"))
try:
    cursor.reset()
except ValueError as error:
    print(type(error).__name__)
    print(str(error))

cursor = np.nditer(np.array([]), flags=["zerosize_ok"])
print(cursor.finished)
print(next(cursor, "end"))
cursor = np.ndindex(1000000000, 1000000000)
print(next(cursor))
print(next(cursor))
cursor = np.ndindex(matrix.shape)
print(next(cursor))
