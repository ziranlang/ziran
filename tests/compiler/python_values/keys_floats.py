import bisect
import copy
import datetime
import decimal
import difflib
import functools
import heapq
import itertools
import operator
import statistics
from collections import ChainMap, Counter, OrderedDict, defaultdict, deque, namedtuple


# Equal values stay equal as keys and elements, even when they are different objects.
x = 1.5
w = 2.0
other = 1.0 + 1.0
nan = float("nan")


class Point:
    def __init__(self, value):
        self.value = value

    def __eq__(self, right):
        if not isinstance(right, Point):
            return NotImplemented
        return self.value == right.value

    def __hash__(self):
        return 1


def show(name, value):
    try:
        text = repr(value())
    except Exception as error:
        text = type(error).__name__ + ": " + str(error)
    print(name, "=>", text)


def numbers():
    counts = defaultdict(int)
    counts[w] += 1
    counts[other] += 1
    return counts


Pair = namedtuple("Pair", "a b")
calls = []


@functools.lru_cache(maxsize=None)
def slow(value):
    calls.append(value)
    return value


def cached(*values):
    calls.clear()
    slow.cache_clear()
    for value in values:
        slow(value)
    return len(calls)


show("counter", lambda: sorted(Counter([w, other, x]).values()))
show("counter tuples", lambda: Counter([(w, 1), (other, 1), (x, 1)])[(2.0, 1)])
show("counter points", lambda: Counter([Point(1), Point(1), Point(2)])[Point(1)])
show("counter int", lambda: Counter([w, 2, 2])[2])
show("counter bool", lambda: Counter([True, 1, 1.0])[1])
show("counter text", lambda: Counter("hello")["l"])
show("counter sum", lambda: (Counter([w]) + Counter([other]))[2.0])
show("counter difference", lambda: (Counter([w, w]) - Counter([other]))[2.0])
show("counter nan", lambda: Counter([nan, nan])[nan])
show("counter nans", lambda: len(Counter([nan, float("nan")])))
show("most common", lambda: Counter([x, w, other]).most_common(1)[0][1])
show("deque count", lambda: deque([w, x, other]).count(2.0))
show("deque index", lambda: deque([x, w]).index(other))
show("deque in", lambda: other in deque([w]))
show("deque not in", lambda: 2.5 in deque([w]))
show("deque none", lambda: None in deque([w, 0]))
show("deque list", lambda: [w] in deque([(other,), [other]]))
show("deque tuple", lambda: deque([[w], (w,)]).index((other,)))
show("deque dict", lambda: {"a": other} in deque([{"a": w}]))
show("deque other dict", lambda: {"a": other} in deque([{"b": w}]))
show("deque set", lambda: {1, 2} in deque([{2, 1}]))
show("deque bytes", lambda: b"ab" in deque([b"ab"]))
show("deque point", lambda: Point(w) in deque([Point(other)]))
show("deque point 2", lambda: 2 in deque([Point(2)]))
show("deque equal", lambda: deque([w, (x, 1)]) == deque([other, (1.5, 1)]))
show("ordered", lambda: len(OrderedDict([(w, 1), (other, 2)])))
show("ordered get", lambda: OrderedDict([(w, 1)])[other])
show("default", lambda: numbers()[2.0])
show("default in", lambda: other in numbers())
show("cache", lambda: cached(w, other, 2.0, x))
show("cache tuple", lambda: cached((w, 1), (other, 1)))
show("groups", lambda: [len(list(g)) for k, g in itertools.groupby([w, other, x])])
show("group tuples", lambda: len(list(itertools.groupby([(w, 1), (other, 1)]))))
show("bisect left", lambda: bisect.bisect_left([1.0, w, 3.0], other))
show("bisect right", lambda: bisect.bisect_right([1.0, w, 3.0], other))
show("heap", lambda: heapq.nsmallest(2, [(other, 3), (w, 1), (x, 9)])[1][1])
show("multimode", lambda: len(statistics.multimode([x, w, other])))
show("mode", lambda: statistics.mode([x, w, other]) == 2)
show("deepcopy", lambda: copy.deepcopy({"a": [w, x]}))
show("copy", lambda: copy.copy([w]))
show("matcher", lambda: difflib.SequenceMatcher(None, [x, w], [1.5, other]).ratio() == 1)
show("large", lambda: 2.0 ** 70 in deque([2 ** 70]))
show("large 2", lambda: Counter([2 ** 70, 2.0 ** 70])[2 ** 70])
show("exact", lambda: 2.0 ** 53 in deque([2 ** 53 + 1]))
show("exact 2", lambda: 2 ** 70 + 1 in deque([2.0 ** 70]))
show("large tuple", lambda: (2 ** 70, w) in deque([(2 ** 70, other)]))
show("chain", lambda: ChainMap({w: 1})[other])
show("chain in", lambda: other in ChainMap({w: 1}))
show("getter", lambda: operator.itemgetter(other)({w: 1}))
show("named", lambda: Pair(w, 1) == Pair(other, 1))
show("named tuple", lambda: Pair(w, 1) in deque([(other, 1)]))
show("named not", lambda: Pair(w, 1) == Pair(other, 2))
show("named list", lambda: Pair(w, 1) == [w, 1])
show("decimal", lambda: w in deque([decimal.Decimal(2)]))
show("date", lambda: Counter([datetime.date(2020, 1, 1)] * 2)[datetime.date(2020, 1, 1)])
