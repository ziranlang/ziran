# Covers: FunctionDef Call Return IfExp
def decorate(f):
    def apply(x):
        return f(x) + 1
    return apply
@decorate
def square(x):
    return x * x
def factorial(n):
    return 1 if n < 2 else n * factorial(n - 1)
print(square(5), factorial(25))
