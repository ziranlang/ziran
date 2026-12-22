from collections import namedtuple, deque, Counter, OrderedDict, defaultdict
import datetime, decimal, fractions
import datetime as d
from pathlib import Path

def show(name, f):
    try:
        r = repr(f())
    except Exception as e:
        r = type(e).__name__
    print(name, "=>", r)

N = namedtuple("N", "a b")
u = d.timezone.utc
z = d.timezone(d.timedelta(hours=2))
show("nt key", lambda: {N(1, 2): 3}[N(1, 2)])
show("nt tuple key", lambda: {(1, 2): 3}[N(1, 2)])
show("nt key tuple", lambda: {N(1, 2.0): 3}[(1, 2)])
show("nt set", lambda: len({N(1, 2), N(1, 2), (1, 2)}))
show("nt hash", lambda: hash(N(1, 2)) == hash((1, 2)))
show("nt list", lambda: {N([1], 2): 3})
show("date", lambda: {datetime.date(2020, 1, 1): 1}[datetime.date(2020, 1, 1)])
show("delta", lambda: {datetime.timedelta(2.0): 1}[datetime.timedelta(2)])
show("dt", lambda: len({datetime.datetime(2020, 1, 1), datetime.datetime(2020, 1, 1)}))
show("time", lambda: len({datetime.time(1), datetime.time(1)}))
show("dec", lambda: {decimal.Decimal(2): 1}[2.0])
show("frac", lambda: {fractions.Fraction(1, 2): 1}[0.5])
show("counter", lambda: {Counter(): 1})
show("deque", lambda: {deque(): 1})
show("od", lambda: {OrderedDict(): 1})
show("dd", lambda: {defaultdict(int): 1})
show("nt lt", lambda: N(1, 2) < N(1, 3))
show("nt sort", lambda: sorted([N(2, 1), N(1, 2)])[0].a)
show("nt ne", lambda: N(1, 2) != N(1, 2))
show("nt in", lambda: N(1, 2) in [N(1, 2)])
show("time eq", lambda: d.time(1, 2) == d.time(1, 2))
show("time lt", lambda: d.time(1, 2) < d.time(1, 3))
show("tz eq", lambda: d.timezone(d.timedelta(0)) == u)
show("aware eq", lambda: d.datetime(2020, 1, 1, 2, tzinfo=z) == d.datetime(2020, 1, 1, 0, tzinfo=u))
show("aware naive", lambda: d.datetime(2020, 1, 1) == d.datetime(2020, 1, 1, tzinfo=u))
show("date dt", lambda: d.date(2020, 1, 1) == d.datetime(2020, 1, 1))
show("aware set", lambda: len({d.datetime(2020, 1, 1, 2, tzinfo=z), d.datetime(2020, 1, 1, 0, tzinfo=u)}))
show("tz key", lambda: len({u, d.timezone.utc, d.timezone(d.timedelta(0))}))
show("sorted", lambda: [x.day for x in sorted([d.date(2020, 1, 3), d.date(2020, 1, 1)])])
show("max", lambda: max(d.date(2020, 1, 3), d.date(2020, 1, 1)).day)
show("delta key", lambda: {d.timedelta(hours=24): 1}[d.timedelta(1)])
show("path", lambda: {Path("a/b"): 1}[Path("a/b")])
show("path set", lambda: len({Path("a"), Path("a"), Path("b")}))
show("path hash", lambda: hash(Path("a")) == hash(Path("a")))
show("counter range", lambda: sorted(Counter(range(3)).items()))
show("counter set", lambda: sorted(Counter({1, 2}).items()))
show("counter bytes", lambda: Counter(bytes(b"aa"))[97])
