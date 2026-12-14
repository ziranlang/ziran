# Covers: Assign AnnAssign AugAssign NamedExpr Name While For If Break Continue Pass Expr
n: int = 0
while (k := n + 1) < 12:
    n = k
    if n == 2:
        continue
    if n == 5:
        break
    print(n)
else:
    print('unexpected')
for i in range(5, 0, -2):
    n += i
else:
    pass
print(n, k, i)
