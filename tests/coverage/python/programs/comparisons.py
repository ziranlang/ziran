# Covers: Compare Eq NotEq Lt LtE Gt GtE Is IsNot In NotIn BoolOp And Or Not IfExp
x = [1, 2]
y = x
print(x == [1, 2], x != [], 1 < 2 <= 2, 3 > 2 >= 2, x is y, x is not [1, 2])
print(2 in x, 3 not in x, not [], '' or 4, x and 7, 1 if {} else 2)
print(0 and 1 / 0, 8 or 1 / 0, 3 < 1 < 1 / 0)
