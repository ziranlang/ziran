local calendar = require("time.calendar")

local day = calendar.dayOrdinal(20240228)
print(calendar.calendarDate(day + 1))
print(calendar.calendarDate(day + 2))
