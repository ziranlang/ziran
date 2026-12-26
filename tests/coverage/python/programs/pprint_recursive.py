# Covers: stdlib.pprint
# Calls: stdlib.pprint.isreadable stdlib.pprint.isrecursive stdlib.pprint.saferepr
from pprint import isrecursive, isreadable, saferepr, PrettyPrinter

x = []
y = {'key': x}
x.append(y)
for obj in [x, y, [x], 2, None, {'a': []}]:
    print(isrecursive(obj), isreadable(obj), '<Recursion on ' in saferepr(obj))
shared = ['hi']
print(isrecursive([shared, shared]), saferepr([shared, shared]))
print(PrettyPrinter().format([1, [2, [3]]], {}, 2, 0))
for args in ({'indent': -1}, {'depth': 0}, {'width': 0}):
    try:
        PrettyPrinter(**args)
    except ValueError as error:
        print(str(error))
