# Covers: stdlib.bisect
# Calls: stdlib.bisect.bisect stdlib.bisect.insort stdlib.bisect.insort_left stdlib.bisect.insort_right
import bisect

rows = [(1, 'a'), (3, 'b'), (3, 'c'), (4, 'd')]
def rank(row):
    return row[0]

print(bisect.bisect(rows, 3, key=rank), bisect.bisect(rows, 3, 0, 2, key=rank))
print(bisect.insort_left(rows, (3, 'left'), key=rank), rows)
print(bisect.insort_right(rows, (3, 'right'), key=rank), rows)
print(bisect.insort(rows, (3, 'last'), key=rank), rows)
try:
    bisect.insort(rows, (5, 'end'), lo=-1, key=rank)
except ValueError as error:
    print(str(error), len(rows))
