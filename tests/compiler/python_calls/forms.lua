local m = require("./package.c")
local c = m.counter(1.0)
local alias, group = m.count, m.Group.count
for _, line in ipairs({m.count(2.5, 3), (m.count)(2.5, 3), alias(2.5, 3), m.Group.count(2.5, 3), group(2.5, 3),
    m.Group.deep.count(2.5, 3), m.Counter.count(2.5, 3), c:count(2.5, 3), m.count(), c:count()}) do
  print(line)
end
