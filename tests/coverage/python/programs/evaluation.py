# Covers: Compare BoolOp Call FunctionDef
def tick(x, seen=[]):
    seen.append(x)
    print(seen)
    return x
print(1 < tick(4) < tick(9), 5 < tick(0) < tick(6))
print(tick(1) or tick(3), tick(0) and tick(5))
