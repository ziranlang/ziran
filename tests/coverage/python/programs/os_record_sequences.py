# Covers: stdlib.os.sched_param stdlib.os.stat_result stdlib.os.statvfs_result stdlib.os.terminal_size stdlib.os.times_result stdlib.os.uname_result
# Calls: stdlib.os.sched_param.count stdlib.os.sched_param.index stdlib.os.stat_result.count stdlib.os.stat_result.index stdlib.os.statvfs_result.count stdlib.os.statvfs_result.index stdlib.os.terminal_size.count stdlib.os.terminal_size.index stdlib.os.times_result.count stdlib.os.times_result.index stdlib.os.uname_result.count stdlib.os.uname_result.index
import os

record = os.sched_param(11)
print(record.count(record[0]), record.index(record[-1]))
try:
    record.index('missing')
except ValueError as error:
    print(str(error))

record = os.terminal_size((0, 1))
print(record.count(record[0]), record.index(record[-1]))
try:
    record.index('missing')
except ValueError as error:
    print(str(error))

record = os.times_result((0.25, 0.5, 1, 2, 3))
print(record.count(record[0]), record.index(record[-1]))
try:
    record.index('missing')
except ValueError as error:
    print(str(error))

record = os.uname_result(('Z', 'host', '1.0', 'v1', 'x86'))
print(record.count(record[0]), record.index(record[-1]))
try:
    record.index('missing')
except ValueError as error:
    print(str(error))

record = os.statvfs_result((0, 1, 2, 3, 4, 5, 6, 7, 8, 9))
print(record.count(record[0]), record.index(record[-1]))
try:
    record.index('missing')
except ValueError as error:
    print(str(error))

record = os.stat_result((0, 1, 2, 3, 4, 5, 6, 7, 8, 9))
print(record.count(record[0]), record.index(record[-1]))
try:
    record.index('missing')
except ValueError as error:
    print(str(error))

for make in (os.terminal_size, os.stat_result, os.statvfs_result, os.times_result, os.uname_result):
    for values in ((), tuple(range(20)), 37):
        try:
            make(values)
        except TypeError as error:
            print(str(error))
print(os.sched_param(sched_priority=12), os.terminal_size(sequence=(80, 25)))
for make in (os.terminal_size, os.sched_param):
    try:
        make()
    except TypeError as error:
        print(str(error))
    try:
        make((1, 2), None)
    except TypeError as error:
        print(str(error))
try:
    os.terminal_size((2, 3), unexpected=3)
except TypeError as error:
    print(str(error))
try:
    os.terminal_size((2, 3), sequence=(2, 3))
except TypeError as error:
    print(str(error))
