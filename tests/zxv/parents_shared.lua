-- Values of one language in another: what they have, and whose names they answer to.
local ts = require("./parents_shared_module.ts")

local record, shape, list = ts.record(), ts.shape(), ts.list()
print("Lua sees", record.unit, record.count, record.nothing, shape.sides, shape:describe(), #list, list[3])
print("Python sees", ts.python(record, shape, list))
print("Lua made", ts.used({ name = "lua" }))
print("Python made", ts.pythonMade())

-- A change to the parent of records reaches every record without one of its own.
ts.share("seen")
print("shared", ts.shared(record), ts.shared(shape), ts.shared({}), rawget({}, "shared"))
ts.unshare()
print("shared", ts.shared(record), ts.shared({}))
