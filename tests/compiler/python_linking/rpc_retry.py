import xmlrpc.client as rpc

class Counter:
    def __init__(self):
        self.attempts = 0

    @property
    def system(self):
        return self

    def multicall(self, calls):
        self.attempts += 1
        if self.attempts == 1:
            calls[0]['methodName'] = 'changed'
            raise RuntimeError('retry')
        return [[call] for call in calls]

queue = rpc.MultiCall(Counter())
print(isinstance(queue, rpc.MultiCall), callable(queue), callable(queue.name))
queue.name.length(1, 2)
queue.other(3)
try:
    queue()
except RuntimeError as e:
    print(str(e))
print(list(queue()))
print(list(queue.__call__()))
results = rpc.MultiCallIterator([[1], {'faultCode': 1, 'faultString': 'bad'}, [2]])
try:
    print(list(results))
except rpc.Fault as e:
    print(e.faultCode, e.faultString)
print(results[2], results.__getitem__(i=0))
