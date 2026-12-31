# Covers: ClassDef Attribute builtin.dir builtin.vars
class __Box:
    __value = 7
    __literal__ = 'kept'

    def __read(self, __offset):
        return self.__value + __offset

    def read(self):
        return self.__read(_Box__offset=2)

    class __Nested:
        __value = 11


class Child(__Box):
    __value = 13

    def pair(self):
        return self.read(), self.__value


class ___:
    __value = 17


print(Child().pair(), __Box.__literal__, ___.__value)
print(__Box._Box__read.__name__, __Box._Box__Nested.__name__)
print(__Box._Box__Nested._Nested__value)
print(sorted(name for name in vars(__Box) if name.endswith('__value')))
print([name for name in dir(Child()) if name.endswith('__value')])
print(getattr(__Box, '__value', 'missing'))


class Scope:
    def lookup(self, __x):
        def increment():
            nonlocal __x
            __x += 1
        increment()
        try:
            raise ValueError(__x)
        except ValueError as __error:
            return str(__error), dict(__x=3)


print(Scope().lookup(4))
