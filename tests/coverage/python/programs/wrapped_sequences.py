# Covers: stdlib.collections
# Calls: stdlib.collections.UserList stdlib.collections.UserList.append stdlib.collections.UserList.clear stdlib.collections.UserList.copy stdlib.collections.UserList.count stdlib.collections.UserList.extend stdlib.collections.UserList.index stdlib.collections.UserList.insert stdlib.collections.UserList.pop stdlib.collections.UserList.remove stdlib.collections.UserList.reverse stdlib.collections.UserList.sort stdlib.collections.deque.clear stdlib.collections.deque.extendleft
from collections import UserList, deque

values = UserList([3, 7, 3])
values.append(2)
values.insert(0, 5)
values.extend([9, 6])
print(values.data, values.count(3), values.index(3, 2))
held = values.copy()
values.remove(3)
print(values.pop(2), values.data)
values.reverse()
print(values.data)
values.sort(key=lambda n: n % 3)
print(values.data, held.data)
values.clear()
print(len(values), len(held))
queue = deque([1, 2, 3], maxlen=4)
queue.extendleft([4, 5, 6])
print(queue.maxlen, list(queue))
queue.clear()
print(queue.maxlen, list(queue))
