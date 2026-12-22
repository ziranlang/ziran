from types import SimpleNamespace as N
a=N(x=1,y="b'c"); b=N(y="b'c",x=1)
print(a==b, a!=b, a, repr(a), [a], {1:a}, str(a), f"{a}")
print(N({"q":2}).q, N([("z",3)]), a.__dict__)
a.w=5; del a.x; print(a)
try: del a.nope
except AttributeError as e: print(e)
