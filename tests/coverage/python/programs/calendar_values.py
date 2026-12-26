# Covers: stdlib.calendar
# Reads: stdlib.calendar.Day.denominator stdlib.calendar.Day.imag stdlib.calendar.Day.numerator stdlib.calendar.Day.real stdlib.calendar.IllegalMonthError.args stdlib.calendar.IllegalWeekdayError.args stdlib.calendar.Month.denominator stdlib.calendar.Month.imag stdlib.calendar.Month.numerator stdlib.calendar.Month.real
import calendar as c

for item in (c.Day.MONDAY, c.Day.SATURDAY, c.Month.MARCH, c.Month.DECEMBER):
    print(item.real, item.imag, item.numerator, item.denominator)
for error in (c.IllegalMonthError(14), c.IllegalWeekdayError(9)):
    print(error.args)
