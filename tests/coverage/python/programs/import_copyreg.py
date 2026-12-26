# Covers: stdlib.copyreg stdlib.copy
# Calls: stdlib.copyreg.add_extension stdlib.copyreg.clear_extension_cache stdlib.copyreg.pickle stdlib.copyreg.remove_extension
import copy
import copyreg
from copyreg import add_extension as register


class Record:
    def __init__(self, data):
        self.data = data

    def __reduce__(self):
        return Record, (self.data,), {'kind': 'method'}


def reduce_record(item):
    return Record, (item.data,), {'kind': 'registered', 'link': item}


item = Record([3])
print(copy.copy(item).kind)
print(copyreg.pickle(Record, reduce_record, Record))
print(copyreg.dispatch_table[Record] is reduce_record)
first = copy.copy(item)
second = copy.deepcopy(item)
item.data.append(4)
print(first.kind, first.data, first.link is item)
print(second.kind, second.data, second.link is second)
del copyreg.dispatch_table[Record]
print(copy.deepcopy(item).kind)
register('example', 'Record', 700)
register('example', 'Record', 700)
for name, number in [('Other', 700), ('Record', 701), ('Bad', 0), ('Bad', 2**31)]:
    try:
        register('example', name, number)
    except ValueError:
        print(name, number)
copyreg.remove_extension('example', 'Record', 700)
register('example', 'Other', 700)
try:
    copyreg.remove_extension('example', 'Record', 700)
except ValueError:
    print('mismatch')
print(copyreg.clear_extension_cache())
try:
    copyreg.pickle(Record, 1)
except TypeError:
    print('invalid reducer')
