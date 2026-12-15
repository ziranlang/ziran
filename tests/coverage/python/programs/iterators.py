# Covers: For Call Tuple ListComp builtin.iter builtin.next builtin.zip builtin.enumerate builtin.filter builtin.len
values = range(9, -2, -2)
print(len(values), values[-1], list(values), next(iter(values)))
it = filter(lambda v: v % 3, values)
print(next(it), list(it))
for i, (x, y) in enumerate(zip([3, 4], [7, 8, 9]), 1):
    print(i, x, y)
print([x for x in values if x > 4])
