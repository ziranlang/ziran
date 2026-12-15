# Covers: stdlib.copy
import copy


class Token:
    def __init__(self, value):
        self.value = value

    def __reduce_ex__(self, protocol):
        return (Token, (self.value,), {'protocol': protocol})

    def __setstate__(self, state):
        self.protocol = state['protocol']


class Frozen:
    def __reduce__(self):
        return 'singleton'


class Sequence:
    def __reduce__(self):
        return list, (), None, iter([1, 2, 3])


class Items:
    def __reduce__(self):
        return dict, (), None, None, iter([('z', 4), ('a', 7)])


t = Token([1])
u = copy.deepcopy(t)
print(u.protocol, u.value is t.value, u.value)
f = Frozen()
print(copy.copy(f) is f, copy.deepcopy(f) is f)
print(copy.copy(Sequence()), copy.deepcopy(Items()))
