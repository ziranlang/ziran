local csv = require("csv.csv")

local rows = csv.parse('city,region\n"Lima, Peru",PE', ",")
print(rows[2][1])
print(csv.format(rows, "|"))
