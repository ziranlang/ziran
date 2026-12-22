import package as m
from package import count

c = m.counter(1.0)
alias, group = m.count, m.Group.count
for line in (m.count(2.5, 3), count(2.5, 3), alias(2.5, 3), m.Group.count(2.5, 3), group(2.5, 3),
             m.Group.deep.count(2.5, 3), m.Counter.count(2.5, 3), c.count(2.5, 3), m.count(), c.count()):
    print(line)
