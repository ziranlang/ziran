# Covers: Call builtin.type
class Base:
    def __init_subclass__(cls, *, label, **kw):
        super().__init_subclass__(**kw)
        cls.label = label


options = {'label': 'from mapping'}
child = type('Child', (Base,), {}, **options)
print(child.__name__, child.label, issubclass(child, Base))
try:
    type('Duplicate', (Base,), {}, label='first', **options)
except TypeError as exc:
    print(type(exc).__name__, 'multiple values' in str(exc), 'label' in str(exc))
print(type('Empty', (), {}, **{}).__name__)
