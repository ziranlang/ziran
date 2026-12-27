# Covers: stdlib.time.struct_time
# Calls: stdlib.time.struct_time.count stdlib.time.struct_time.index
import time

record = time.struct_time((2000, 2, 29, 12, 1, 2, 1, 60, 0, 'UTC', 0))
print(record.count(2), record.count(0), record.count('UTC'))
print(record.index(2), record.index(2, 2), record.index(1, -4, -1))
try:
    record.index('UTC')
except ValueError as error:
    print(str(error))
