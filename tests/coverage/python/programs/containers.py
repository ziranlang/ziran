# Covers: List Tuple Dict Set Subscript Slice Delete builtin.sorted
xs = [1, 2, 3, 4, 5]
xs[-1] += 2
del xs[1]
xs.append(9)
print(xs[::-1], xs[1:4:2], (xs[-1],), 'a🐍z'[1])
d = {'x': 1, 'y': 2}
d['x'] += 4
del d['y']
print(d, d.get('y', 12), sorted({4, 2, 4}))
