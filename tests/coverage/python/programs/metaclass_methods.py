# Covers: builtin.type.mro
class A:
    pass


class B(A):
    pass


class C(A):
    pass


class D(B, C):
    pass


print([cls.__name__ for cls in type.mro(D)])
print(type.mro(D) == D.mro(), type.mro(int) == [int, object])
for call in (lambda: type.mro(), lambda: type.mro(1), lambda: type.mro(int, object), lambda: D.mro(1)):
    try:
        call()
    except TypeError as error:
        print(str(error))
