local formula = require("formula.reference")

local copy = formula.relocate("=A1*$B$2", 2, 1)
print(formula.shiftReferences(copy, "Sales", table.torecord({
  ["local"] = true,
  rows = true,
  start = 0,
  count = 1
})))
