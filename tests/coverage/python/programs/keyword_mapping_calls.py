# Covers: Call
class Options:
    def keys(self):
        print('keys')
        return ['filter', 'limit']

    def __getitem__(self, key):
        print('get', key)
        return key.upper()


def receive(**kwargs):
    print(list(kwargs.items()))


receive(**Options())
try:
    receive(filter='first', **Options())
except TypeError as exc:
    print(type(exc).__name__, 'filter' in str(exc))
