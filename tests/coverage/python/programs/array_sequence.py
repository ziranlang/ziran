# Covers: stdlib.array
from array import array

values = array('i', range(30))
result = 0
for i in range(30):
    values[i] += i
    result += values[i]
print(result, values[::5])
items = [values]
items[0] *= 2
print(items[0] is values, len(values), sum(values))
nums = list(range(10))
del nums[-2::-3]
print(nums)
