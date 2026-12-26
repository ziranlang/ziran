# Covers: stdlib.operator stdlib.operator.abs stdlib.operator.add stdlib.operator.and_ stdlib.operator.attrgetter stdlib.operator.call stdlib.operator.concat stdlib.operator.contains stdlib.operator.countOf stdlib.operator.delitem stdlib.operator.eq stdlib.operator.floordiv stdlib.operator.ge stdlib.operator.getitem stdlib.operator.gt stdlib.operator.iadd stdlib.operator.iand stdlib.operator.iconcat stdlib.operator.ifloordiv stdlib.operator.ilshift stdlib.operator.imatmul stdlib.operator.imod stdlib.operator.imul stdlib.operator.index stdlib.operator.indexOf stdlib.operator.inv stdlib.operator.invert stdlib.operator.ior stdlib.operator.ipow stdlib.operator.irshift stdlib.operator.is_ stdlib.operator.is_not stdlib.operator.isub stdlib.operator.itemgetter stdlib.operator.itruediv stdlib.operator.ixor stdlib.operator.le stdlib.operator.length_hint stdlib.operator.lshift stdlib.operator.lt stdlib.operator.matmul stdlib.operator.methodcaller stdlib.operator.mod stdlib.operator.mul stdlib.operator.ne stdlib.operator.neg stdlib.operator.not_ stdlib.operator.or_ stdlib.operator.pos stdlib.operator.pow stdlib.operator.rshift stdlib.operator.setitem stdlib.operator.sub stdlib.operator.truediv stdlib.operator.truth stdlib.operator.xor
import operator as op


class Vector:
    def __init__(self, value):
        self.value = value

    def __index__(self):
        return self.value

    def __matmul__(self, other):
        return self.value * other.value

    def __imatmul__(self, other):
        self.value *= other.value
        return self


for x, y in ((7, 2), (-8, 3), (4, 4)):
    print(op.add(x, y), op.sub(x, y), op.mul(x, y), op.floordiv(x, y), op.truediv(x, y),
          op.mod(x, y), op.pow(x, y), op.neg(x), op.pos(x), op.abs(x))
    print(op.lt(x, y), op.le(x, y), op.eq(x, y), op.ne(x, y), op.ge(x, y), op.gt(x, y))
    print(op.and_(x, y), op.or_(x, y), op.xor(x, y), op.inv(x), op.invert(x),
          op.lshift(x, y), op.rshift(x, y))
    print(op.iadd(x, y), op.isub(x, y), op.imul(x, y), op.ifloordiv(x, y), op.itruediv(x, y),
          op.imod(x, y), op.ipow(x, y), op.iand(x, y), op.ior(x, y), op.ixor(x, y),
          op.ilshift(x, y), op.irshift(x, y))

a = Vector(3)
b = Vector(5)
print(op.matmul(a, b), op.index(a), op.attrgetter('value')(b))
result = op.imatmul(a, b)
print(op.is_(result, a), op.is_not(result, b), a.value, result.value)
items = ['a', 'b', 'a']
print(op.length_hint(items), op.truth(items), op.not_(items), op.contains(items, 'b'))
print(op.countOf(items, 'a'), op.indexOf(items, 'b'), op.getitem(items, -1))
print(op.itemgetter(1, -1)(items), op.methodcaller('replace', 'a', 'x')('banana'))
print(op.setitem(items, 1, 'c'), items)
print(op.delitem(items, -1), items)
print(op.concat(items, ['d']), items)
print(op.iconcat(items, ['e']) is items, items)
print(op.call(sorted, items, reverse=True))
