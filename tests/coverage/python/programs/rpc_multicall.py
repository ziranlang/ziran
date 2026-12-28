# Covers: stdlib.xmlrpc.client.MultiCall stdlib.xmlrpc.client.MultiCallIterator
from xmlrpc.client import Fault, MultiCall, MultiCallIterator, dumps, loads


class Calculator:
    def __init__(self):
        self.system = self

    def multicall(self, calls):
        print([isinstance(call['params'], tuple) for call in calls])
        request = dumps((calls,), methodname='system.multicall')
        (batch,), method = loads(request)
        print(method, batch)
        calls.clear()
        replies = []
        for call in batch:
            if call['methodName'] == 'math.add':
                replies.append([sum(call['params'])])
            elif call['methodName'] == 'echo':
                replies.append([call['params']])
            else:
                replies.append({'faultCode': 17, 'faultString': call['methodName']})
        (results,), method = loads(dumps((replies,), methodresponse=True))
        return results


batch = MultiCall(server=Calculator())
print(type(batch).__name__, repr(batch).startswith('<MultiCall at 0x'), list(batch()))
add = batch.math.add
print(add(2, -5), batch.echo('π & <', [3, 4]), add(11, 12, 13))
first = batch()
print(isinstance(first, MultiCallIterator), list(first), first[-1])
batch.unknown.command()
second = batch()
print(second[0], first.results)
try:
    print(second[3])
except Fault as error:
    print(error.faultCode, error.faultString)

rows = MultiCallIterator(results=[[7, 8], [], ('invalid',), 42, {}])
for index in (0, 1, 2, 3, 4, 5, -6):
    try:
        print(rows[index])
    except (IndexError, KeyError, ValueError) as error:
        print(type(error).__name__, str(error))
rows.results = [['replaced'], [False]]
print(list(rows), rows[-2])
for call in (lambda: batch(1), lambda: batch.echo(x=3)):
    try:
        call()
    except TypeError as error:
        print(type(error).__name__)
