# Covers: ClassDef Assign AnnAssign builtin.hash builtin.property builtin.staticmethod builtin.classmethod
class Base:
    def __init__(self, value):
        self.value = value

    def code(self, offset=0):
        return self.value + offset

    def __hash__(self):
        return self.value


class Derived(Base):
    __hash__ = Base.__hash__
    alias = Base.code
    annotated: object = Base.code
    constant = 13
    shared = []


first = Derived(7)
second = Derived(11)
print(hash(first), hash(second), first.alias(), second.alias(3))
print(first.annotated(2), second.annotated(), first.constant)
first.shared.append('shared')
print(second.shared, Derived.alias(first, 5))


class Descriptors:
    def __init__(self, value):
        self.value = value

    twice = property(lambda self: self.value * 2)
    plain = staticmethod(lambda value: value + 1)
    named = classmethod(lambda cls: cls.__name__)


obj = Descriptors(9)
print(obj.twice, obj.plain(4), obj.named(), Descriptors.named())


def plain_function(self, value):
    return self.value + value


class AssignedKinds:
    def __init__(self, value):
        self.value = value

    builtin = len
    annotated_builtin: object = len
    plain = plain_function
    anonymous = lambda self, value: self.value * value


kinds = AssignedKinds(6)
print(kinds.builtin([1, 2]), kinds.annotated_builtin([1, 2, 3]))
print(kinds.plain(2), kinds.anonymous(3))
