# Covers: While Yield Await NamedExpr
# Loops whose test waits: yield and await in while.
import asyncio
def g():
    n = 0
    while (yield n):
        n += 1
    print('end', n)
it = g(); print(next(it), it.send(1), it.send(2))
try: it.send(0)
except StopIteration as e: print('stop', e.value)
def h():
    total = 0
    while (x := (yield total)) is not None and x < 10:
        if x == 3: continue
        total += x
    else:
        print('else', x)
    return total
it = h(); next(it); print(it.send(3), it.send(4), it.send(5))
try: it.send(None)
except StopIteration as e: print('stop', e.value)
async def ready(n):
    await asyncio.sleep(0); return n
async def m():
    n = 3; out = []
    while await ready(n):
        n -= 1
        if n == 1: continue
        out.append(n)
    else: out.append('else')
    while (v := await ready(n)) < 2:
        n += 1
        if n == 2: break
        out.append(v)
    return out
print(asyncio.run(m()))
def k():
    while not (yield 1): pass
    while (yield 2) and (yield 3): print('b')
    return 'done'
it = k(); print(next(it), it.send(0), it.send(1), it.send(1), it.send(1), it.send(1))
try: it.send(0)
except StopIteration as e: print(e.value)
