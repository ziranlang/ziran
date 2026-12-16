# Covers: builtin.list builtin.dict builtin.set builtin.str builtin.bytes
items=list([3])
add=items.append
original=items
items=[]
print(add(1), add(2), original, items, add.__self__ is original, add.__name__)
sort=original.sort
print(sort(reverse=True),original)
print(original.clear(),original)
s=set()
put=s.add
print(put(4), put(8), sorted(s))
lookup=dict(x=3).get
print(lookup('x'),lookup('y',5))
join='-'.join
encode=bytes([58]).join
print(join(['a','b']), encode([b'1',b'2']),str('foo').upper())
encoder='añade'.encode
decoder=bytes([195,177]).decode
print(encoder(),decoder())
class Box:
    def __init__(self):
        self.get = 42
    def append(self, value):
        return value + 1
box=Box()
method=box.append
print(box.get,method(5))
