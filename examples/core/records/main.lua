local records = require("records.order")

local names = table.array("beta", "alpha", "alpha")
local order = records.orderedIndices(names)
print(order[1])
print(order[2])
print(names[1])
