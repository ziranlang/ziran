import random as r
def S(f):
    r.seed(5)
    return f()

# Python passes its own float objects to these packages. Each case is compared with
# CPython; known.txt names those that still differ.
x = 1.5
w = 2.0


def show(name, value):
    try:
        text = repr(value())
    except Exception as error:
        text = type(error).__name__ + ": " + str(error)
    print(name, "=>", text)


show('S(lambda: r.uniform(x,w))', lambda: S(lambda: r.uniform(x,w)))
show('S(lambda: r.uniform(w,w))', lambda: S(lambda: r.uniform(w,w)))
show('S(lambda: r.gauss(w,x))', lambda: S(lambda: r.gauss(w,x)))
show('S(lambda: r.triangular(x,w,1.75))', lambda: S(lambda: r.triangular(x,w,1.75)))
show('S(lambda: r.choice([x,w]))', lambda: S(lambda: r.choice([x,w])))
show('S(lambda: r.sample([x,w,3.0],2))', lambda: S(lambda: r.sample([x,w,3.0],2)))
show('S(lambda: r.choices([x,w],[1.0,2.0],k=3))', lambda: S(lambda: r.choices([x,w],[1.0,2.0],k=3)))
show('S(lambda: r.expovariate(w))', lambda: S(lambda: r.expovariate(w)))
show('S(lambda: r.betavariate(w,x))', lambda: S(lambda: r.betavariate(w,x)))
show('S(lambda: r.randrange(w))', lambda: S(lambda: r.randrange(w)))
show('S(lambda: r.randint(1,w))', lambda: S(lambda: r.randint(1,w)))
show('r.Random(1.5).random()', lambda: r.Random(1.5).random())
show('r.Random(2.0).random()', lambda: r.Random(2.0).random())
show('r.Random(2).random()', lambda: r.Random(2).random())
show('S(lambda: r.normalvariate(w,x))', lambda: S(lambda: r.normalvariate(w,x)))
show('S(lambda: r.paretovariate(w))', lambda: S(lambda: r.paretovariate(w)))
show('S(lambda: (lambda l: (r.shuffle(l), l)[1])([1.0,w,x]))', lambda: S(lambda: (lambda l: (r.shuffle(l), l)[1])([1.0,w,x])))
show('r.seed(x)', lambda: r.seed(x))
