import pendulum as p

for value in [p.date(2024, 2, 14), p.datetime(2024, 2, 14, 16, 23, 7)]:
    print(value.next().isoformat(), value.previous(p.FRIDAY).isoformat())
    print(value.set(month=4, day=30).isoformat())
    for unit in ['month', 'quarter', 'year']:
        print(value.first_of(unit).isoformat(), value.last_of(unit).isoformat())
        print(value.first_of(unit, p.MONDAY).isoformat(), value.last_of(unit, p.FRIDAY).isoformat())
        print(value.nth_of(unit, 2, p.WEDNESDAY).isoformat())
    a = value.subtract(days=5)
    b = value.add(days=3)
    print(value.average(a).isoformat(), value.average(b).isoformat())
    print(value.closest(a, b).isoformat(), value.farthest(a, b).isoformat())
x = p.datetime(1999, 12, 31, 23, 55, 47)
print(x.next(p.MONDAY, keep_time=True).isoformat(), x.previous().isoformat())
print(x.on(2024, 2, 29).isoformat(), x.at(3, 4).isoformat())
t = p.time(10, 10)
print(t.closest(p.time(9), p.time(11)).isoformat(), t.farthest(p.time(8), p.time(11)).isoformat())
