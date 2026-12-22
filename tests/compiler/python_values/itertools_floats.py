import itertools as i
import functools
import operator as o
import collections
import heapq
import bisect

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


show('list(i.accumulate([x,w,1.0]))', lambda: list(i.accumulate([x,w,1.0])))
show('list(i.islice(i.count(x),3))', lambda: list(i.islice(i.count(x),3)))
show('list(i.islice(i.count(1.0,0.5),4))', lambda: list(i.islice(i.count(1.0,0.5),4)))
show('list(i.islice(i.count(1,w),3))', lambda: list(i.islice(i.count(1,w),3)))
show('list(i.chain([x],[w]))', lambda: list(i.chain([x],[w])))
show('list(i.repeat(w,2))', lambda: list(i.repeat(w,2)))
show('list(i.repeat(w,w))', lambda: list(i.repeat(w,w)))
show('list(i.product([x,w],repeat=2))', lambda: list(i.product([x,w],repeat=2)))
show('list(i.pairwise([x,w,3.0]))', lambda: list(i.pairwise([x,w,3.0])))
show('list(i.islice([1,2,3],w))', lambda: list(i.islice([1,2,3],w)))
show('functools.reduce(o.add,[x,x])', lambda: functools.reduce(o.add,[x,x]))
show('functools.reduce(o.mul,[w,w])', lambda: functools.reduce(o.mul,[w,w]))
show('o.add(1.0,1)', lambda: o.add(1.0,1))
show('o.truediv(4,w)', lambda: o.truediv(4,w))
show('o.floordiv(x,1.0)', lambda: o.floordiv(x,1.0))
show('o.index(w)', lambda: o.index(w))
show('o.neg(w)', lambda: o.neg(w))
show('o.pow(w,2)', lambda: o.pow(w,2))
show('collections.Counter([w,2,x])', lambda: collections.Counter([w,2,x]))
show('collections.deque([x,w]).index(w)', lambda: collections.deque([x,w]).index(w))
show('list(i.takewhile(lambda v:v<w,[1.0,x,w]))', lambda: list(i.takewhile(lambda v:v<w,[1.0,x,w])))
show('heapq.nsmallest(2,[w,x,1.0])', lambda: heapq.nsmallest(2,[w,x,1.0]))
show('bisect.bisect([1.0,x,w],1.75)', lambda: bisect.bisect([1.0,x,w],1.75))
show('[(k,len(list(g))) for k,g in i.groupby([w,w,x])]', lambda: [(k,len(list(g))) for k,g in i.groupby([w,w,x])])
show('list(i.batched([x,w,1.0],2))', lambda: list(i.batched([x,w,1.0],2)))
show('functools.partial(max,x)(w)', lambda: functools.partial(max,x)(w))
show('list(i.zip_longest([x],[1,2],fillvalue=w))', lambda: list(i.zip_longest([x],[1,2],fillvalue=w)))
show('list(i.compress([x,w],[1.0,0.0]))', lambda: list(i.compress([x,w],[1.0,0.0])))
