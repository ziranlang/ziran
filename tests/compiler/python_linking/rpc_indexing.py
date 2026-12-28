from xmlrpc.client import MultiCallIterator, Fault

source = [[12], {'faultCode': 2, 'faultString': 'invalid'}, [42]]
result = MultiCallIterator(source)
print(result.results is source, result[-1], result[True + 1])
print(result[1:2], result[:1])
for key in ('0', 3, -4, slice(0, 0), 1):
    try:
        print(result[key])
    except (IndexError, TypeError, Fault) as exc:
        print(type(exc).__name__)
source[1] = [None]
print(tuple(result), tuple(result))
