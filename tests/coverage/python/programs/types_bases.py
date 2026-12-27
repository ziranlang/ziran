# Covers: stdlib.types.resolve_bases stdlib.types.get_original_bases stdlib.types.prepare_class stdlib.types.new_class
from types import resolve_bases, get_original_bases, prepare_class, new_class


class A:
    pass


class B:
    pass


class Expand:
    def __init__(self, bases):
        self.bases = bases

    def __mro_entries__(self, original):
        print('entries', len(original), self is original[0])
        return self.bases


plain = (A, B)
print(resolve_bases(plain) is plain, resolve_bases(()) == ())
roots = (Expand((A, B)), Expand(()))
print(resolve_bases(roots) == plain)
print(resolve_bases((dict[str, int],)) == (dict,))
try:
    resolve_bases((Expand([A]),))
except TypeError as error:
    print(str(error))


def body(space):
    print('body', sorted(space))
    space['field'] = 4


for args in (plain, roots, (list[str],)):
    made = new_class('Pair', args, exec_body=body)
    print(made.field, [base.__name__ for base in made.__bases__])
    print(get_original_bases(made) == args, get_original_bases(made) is args)
    child = new_class('Child', (made,))
    print(get_original_bases(child) == (made,))
print(get_original_bases(int) == (object,), get_original_bases(object) == ())
try:
    get_original_bases(42)
except TypeError as error:
    print(str(error))


class Left(type):
    @classmethod
    def __prepare__(cls, name, bases, **kw):
        print('prepare', cls.__name__, name, len(bases), kw)
        return {'created': name}


class Right(type):
    pass


class Derived(Left):
    pass


class Root(metaclass=Derived):
    pass


for cls, bases in [(type, ()), (Left, (A,)), (Left, (Root,)), (Right, (Root,))]:
    kwargs = {'metaclass': cls, 'key': 12}
    try:
        meta, ns, rest = prepare_class('C', bases, kwargs)
        print(meta.__name__, ns, rest, rest is kwargs, kwargs['metaclass'] is cls)
    except TypeError as error:
        print(str(error))


def build(name, bases, ns, **kwargs):
    return name, len(bases), ns, kwargs


print(new_class('Token', (A,), {'metaclass': build, 'key': 5}, body))
print(Root.created)


class Leaf(Root):
    label = 'child'


print(Leaf.created, Leaf.label, get_original_bases(Leaf) == (Root,))
made = new_class('Extra', (Root,), exec_body=body)
print(type(made) is Derived, made.created, made.field)


class Indexed(list[int]):
    pass


print(get_original_bases(Indexed) == (list[int],))
print(get_original_bases(bool) == (int,))
try:
    new_class('Wrong', [A])
except TypeError as error:
    print(str(error))
