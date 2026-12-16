"""Pinned flatiter state and storage observations for one portable image."""
import numpy as np

a = np.array([[1, 2, 3], [4, 5, 6]], dtype='int16')
f = a.flat
print(f.base is a)
print(iter(f) is f)
print(isinstance(f, np.flatiter))
print(a.flat is a.flat)
print(len(f))
print(f.index)
print(f.coords)
print(int(next(f)))
print(f.index)
print(f.coords)
a.fill(8)
print(int(next(f)))
print(int(f[-1]))
print(f.index)
print(f.coords)
print(int(next(f)))
print(f[[4, 0]].tolist())
print(f.index)
f[1] = 99
print(f.index)
print(a.tolist())
f[[1, 4]] = [7, 9, 11]
print(f.index)
print(f.coords)
print(a.tolist())
f[True] = 42
print(f.index)
print(a.tolist())
copy = f.copy()
copy.fill(0)
print(copy.tolist())
print(a.tolist())
print(f.index)
a.flat = [2, 3]
print(a.tolist())
f = a.flat
print(np.fromiter(f, 'int32', 2).tolist())
print(f.index)
print(int(next(f)))
print(f[False].tolist())
print(f.index)
print(f[np.array([True, False, True, False, False, False])].tolist())
print(f.index)
for i in [6, -7, 1.5, 'x']:
    try:
        f[i]
    except IndexError as error:
        print(type(error).__name__)
        print(str(error))
a.setflags(write=False)
try:
    f[0] = 9
except ValueError as error:
    print(type(error).__name__)
    print(str(error))
try:
    np.flatiter()
except TypeError as error:
    print(type(error).__name__)
    print(str(error))
for a in [np.array(5), np.array([]), np.zeros([2, 0, 3])]:
    f = a.flat
    print(len(f))
    print(f.index)
    print(f.coords)
    print(next(f, 'end'))
    print(f.index)
    print(f.coords)

a = np.array([[1, 2, 3], [4, 5, 6]], dtype='int16')
for bounds in [[None, None, -1], [None, None, -2], [1, 5, 2], [-99, 99, 1], [99, None, -1], [None, -1, -1], [-99, None, -1], [99, -99, 2]]:
    f = a.flat
    next(f)
    print(f[bounds[0]:bounds[1]:bounds[2]].tolist())
    print(f.index)
f = a.flat
next(f)
f[:] = []
print(f.index)
f[:] = [8, 9, 7]
print(a.tolist())
print(f.index)
f[::-1] = [1, 2]
print(a.tolist())
print(f.index)
f[slice(None, None, -2)] = [3, 4]
print(a.tolist())
print(f[slice(1, 6, 2)].tolist())
try:
    f[::0]
except ValueError as error:
    print(type(error).__name__)
    print(str(error))
try:
    f[::1.5]
except TypeError as error:
    print(type(error).__name__)
    print(str(error))
print(a[::-1].tolist())
print(a[-99::-1].tolist())
print(a[99:].tolist())

a = np.array([[1, 2], [3, 4]], dtype='int16')
f = a.flat
next(f)
view = np.asarray(f)
print(view.tolist())
print(view.base is a)
print(view.flags.owndata)
print(view.dtype.name)
print(f.index)
view.fill(9)
print(a.tolist())
print(f.index)
print(np.iterable(f))
print(np.isscalar(f))
print(np.shape(f))
