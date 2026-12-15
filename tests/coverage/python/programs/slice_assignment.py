# Covers: builtin.slice Slice
values = list(range(8))
values[1:3] = [9]
values[::-2] = [1, 2, 3, 4]
print(values, slice(None, None, -1).indices(5))
try:
    values[::2] = [0]
except ValueError:
    print('size mismatch', values)
