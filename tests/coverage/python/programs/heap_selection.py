# Covers: stdlib.heapq
# Calls: stdlib.heapq.heappushpop stdlib.heapq.heapreplace stdlib.heapq.merge stdlib.heapq.nlargest stdlib.heapq.nsmallest
import heapq

heap = [3, 5, 8, 10]
for item in (1, 3, 11):
    print(heapq.heappushpop(heap, item), heap)
print(heapq.heapreplace(heap, 2), heap)
try:
    heapq.heapreplace([], 1)
except IndexError as error:
    print(str(error))
rows = [(2, 'a'), (1, 'b'), (3, 'c'), (2, 'd'), (1, 'e')]
def rank(row):
    return row[0]

for size in (0, 1, 3, 8):
    print(heapq.nsmallest(size, rows, key=rank), heapq.nlargest(size, rows, key=rank))
print(list(heapq.merge([1, 2, 5], [], [0, 2, 4])))
print(list(heapq.merge([(3, 'x'), (2, 'y')], [(3, 'z'), (1, 'w')], key=rank, reverse=True)))
