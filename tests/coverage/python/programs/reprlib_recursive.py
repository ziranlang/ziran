# Covers: stdlib.reprlib
# Calls: stdlib.reprlib.recursive_repr
from reprlib import recursive_repr, Repr

class Link:
    def __init__(self, name):
        self.name = name
        self.next = self

    @recursive_repr(fillvalue='<loop>')
    def __repr__(self):
        return self.name + '(' + repr(self.next) + ')'

one = Link('one')
two = Link('two')
print(one)
one.next = two
two.next = one
print(repr(one), repr(two))
print(Repr(maxother=10).repr(one))
