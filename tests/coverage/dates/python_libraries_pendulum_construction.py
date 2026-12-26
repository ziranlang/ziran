import datetime as dt
import pendulum as p
from pendulum import Date, DateTime, Time

print(Date.min.isoformat(), Date.max.isoformat(), Date.resolution.days)
print(DateTime.min.isoformat(), DateTime.max.isoformat(), DateTime.resolution.microseconds)
print(DateTime.EPOCH.isoformat(), Date.fromtimestamp(1709217000).isoformat())
for timestamp in [-1.25, 0, 1709217000.125]:
    print(DateTime.fromtimestamp(timestamp, p.UTC).isoformat(), DateTime.utcfromtimestamp(timestamp).isoformat())
d = dt.date(2024, 2, 29)
t = dt.time(18, 4, 3, 456)
print(DateTime.combine(d, t).isoformat(), DateTime.combine(d, t, p.UTC).isoformat())
print(DateTime.strptime('2024/02/29 03:45', '%Y/%m/%d %H:%M').isoformat())
x = DateTime.create(2024, 10, 27, 3, fold=0)
print(x.isoformat(), x.fold, DateTime.create(2024, 2, 1).fold)
print(Time.instance(t).isoformat(), DateTime.instance(dt.datetime(2001, 10, 15)).isoformat())
print(p.instance(d).isoformat(), p.instance(t, tz=None).isoformat(), p.instance(x) is x)
