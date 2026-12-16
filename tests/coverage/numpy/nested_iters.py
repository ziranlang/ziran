"""Pinned nested cursor values, linked state and errors; one portable image."""
import numpy as np

parent = np.arange(12).reshape(2, 3, 2)
outer, inner = np.nested_iters(parent, [[1], [0, 2]], flags=["multi_index"])
print(type((outer, inner)).__name__)
print(outer.itersize)
print(inner.itersize)
print(outer.multi_index)
print(inner.multi_index)
print(next(inner).tolist())
print(next(inner).tolist())
print(next(outer).tolist())
print(inner.value.tolist())
print(inner.multi_index)
print(next(outer).tolist())
print(inner.value.tolist())
print(inner.multi_index)
print(next(inner).tolist())
print(inner.iternext())
print(inner.value.tolist())
outer.reset()
print(outer.value.tolist())
print(inner.value.tolist())
print(inner.multi_index)
print(next(outer).tolist())
print(outer.iternext())
print(inner.value.tolist())
print(next(inner).tolist())
print(outer.iternext())
print(outer.iternext())
print(inner.value.tolist())
print(inner.finished)

for order in ["C", "F", "A", "K"]:
    outer, inner = np.nested_iters(parent, [[1, 0], [2]],
                                   flags=["multi_index"], order=order)
    values = []
    coords = []
    for value in outer:
        values.append(value.tolist())
        coords.append(outer.multi_index)
    print(values)
    print(coords)

outer, middle, inner = np.nested_iters(parent, [[0], [1], [2]])
print(next(inner).tolist())
print(next(inner).tolist())
print(middle.iternext())
print(inner.value.tolist())
print(outer.iternext())
print(middle.value.tolist())
print(inner.value.tolist())
middle.reset()
print(inner.value.tolist())
outer.reset()
print(middle.value.tolist())
print(inner.value.tolist())

parent = np.arange(6).reshape(2, 3)
outer, inner = np.nested_iters(parent, [[0], [1]], op_flags=["readwrite"])
retained = next(inner)
retained.fill(9)
print(parent.tolist())
print(outer.iternext())
print(inner.value.tolist())
print(retained.tolist())
inner.value.fill(8)
print(parent.tolist())
print(retained.tolist())
outer.reset()
print(inner.value.tolist())
parent[0, 0] = 7
print(retained.tolist())

left = np.arange(6).reshape(2, 3)
right = np.array([[10, 20, 30]])
outer, inner = np.nested_iters([left, right], [[0], [1]])
print(outer.itersize)
print(inner.itersize)
print([v.tolist() for v in next(inner)])
print([v.tolist() for v in next(inner)])
print(outer.iternext())
print([v.tolist() for v in inner.value])
print([v.tolist() for v in next(inner)])

for axes in [[[], []], [[0], []], [[], [1]]]:
    outer, inner = np.nested_iters(left, axes)
    print([outer.itersize, inner.itersize])
    print(outer.value.tolist())
    print(inner.value.tolist())

for shape in [(0, 3), (2, 0), (0, 0)]:
    outer, inner = np.nested_iters(np.empty(shape), [[0], [1]], flags=["zerosize_ok"])
    print([outer.itersize, inner.itersize])
    print([outer.finished, inner.finished])

for axes in [None, [], [[0]], [0, 1], [[0], [0]], [[-1], [0]],
             [[64], [0]], [[None], [1]], [[0.5], [1]], [[2], [0]]]:
    try:
        np.nested_iters(left, axes)
    except ValueError as error:
        print(type(error).__name__)
        print(str(error))

try:
    np.nested_iters([left, np.arange(3)], [[0], [1]])
except ValueError as error:
    print(type(error).__name__)
    print(str(error))

outer, inner = np.nested_iters(left, [[0], [1]])
outer.close()
print(inner.value.tolist())
print(inner.finished)
