# Covers: stdlib.calendar.APRIL stdlib.calendar.AUGUST stdlib.calendar.DECEMBER stdlib.calendar.Day stdlib.calendar.Day.FRIDAY stdlib.calendar.Day.MONDAY stdlib.calendar.Day.SATURDAY stdlib.calendar.Day.SUNDAY stdlib.calendar.Day.THURSDAY stdlib.calendar.Day.TUESDAY stdlib.calendar.Day.WEDNESDAY stdlib.calendar.Day.from_bytes stdlib.calendar.FEBRUARY stdlib.calendar.FRIDAY stdlib.calendar.IllegalMonthError stdlib.calendar.IllegalWeekdayError stdlib.calendar.JANUARY stdlib.calendar.JULY stdlib.calendar.JUNE stdlib.calendar.MARCH stdlib.calendar.MAY stdlib.calendar.MONDAY stdlib.calendar.Month stdlib.calendar.Month.APRIL stdlib.calendar.Month.AUGUST stdlib.calendar.Month.DECEMBER stdlib.calendar.Month.FEBRUARY stdlib.calendar.Month.JANUARY stdlib.calendar.Month.JULY stdlib.calendar.Month.JUNE stdlib.calendar.Month.MARCH stdlib.calendar.Month.MAY stdlib.calendar.Month.NOVEMBER stdlib.calendar.Month.OCTOBER stdlib.calendar.Month.SEPTEMBER stdlib.calendar.Month.from_bytes stdlib.calendar.NOVEMBER stdlib.calendar.OCTOBER stdlib.calendar.SATURDAY stdlib.calendar.SEPTEMBER stdlib.calendar.SUNDAY stdlib.calendar.THURSDAY stdlib.calendar.TUESDAY stdlib.calendar.WEDNESDAY stdlib.calendar.day_abbr stdlib.calendar.day_name stdlib.calendar.month_abbr stdlib.calendar.month_name
# Calls: stdlib.calendar.Day.as_integer_ratio stdlib.calendar.Day.bit_count stdlib.calendar.Day.bit_length stdlib.calendar.Day.conjugate stdlib.calendar.Day.is_integer stdlib.calendar.Day.to_bytes stdlib.calendar.IllegalMonthError.add_note stdlib.calendar.IllegalMonthError.with_traceback stdlib.calendar.IllegalWeekdayError.add_note stdlib.calendar.IllegalWeekdayError.with_traceback stdlib.calendar.Month.as_integer_ratio stdlib.calendar.Month.bit_count stdlib.calendar.Month.bit_length stdlib.calendar.Month.conjugate stdlib.calendar.Month.is_integer stdlib.calendar.Month.to_bytes
import calendar as c

week = (c.MONDAY, c.TUESDAY, c.WEDNESDAY, c.THURSDAY, c.FRIDAY, c.SATURDAY, c.SUNDAY)
months = (c.JANUARY, c.FEBRUARY, c.MARCH, c.APRIL, c.MAY, c.JUNE, c.JULY, c.AUGUST,
          c.SEPTEMBER, c.OCTOBER, c.NOVEMBER, c.DECEMBER)
print(week == (c.Day.MONDAY, c.Day.TUESDAY, c.Day.WEDNESDAY, c.Day.THURSDAY, c.Day.FRIDAY,
               c.Day.SATURDAY, c.Day.SUNDAY))
print(months == (c.Month.JANUARY, c.Month.FEBRUARY, c.Month.MARCH, c.Month.APRIL,
                 c.Month.MAY, c.Month.JUNE, c.Month.JULY, c.Month.AUGUST, c.Month.SEPTEMBER,
                 c.Month.OCTOBER, c.Month.NOVEMBER, c.Month.DECEMBER))
for item in week:
    print(item.name, item.value, c.day_name[item.value], c.day_abbr[item.value], c.Day(item.value) is item)
for item in months:
    print(item.name, item.value, c.month_name[item.value], c.month_abbr[item.value], c.Month(item.value) is item)
for item in (c.Day.FRIDAY, c.Month.DECEMBER):
    print(item.as_integer_ratio(), item.bit_length(), item.bit_count(), item.is_integer())
    print(item.conjugate(), item.to_bytes(2, 'big'))
print(c.Day.from_bytes(b'\x02').name, c.Month.from_bytes(b'\x06').name)
for error in (c.IllegalMonthError(13), c.IllegalWeekdayError(-1)):
    error.add_note('invalid')
    print(error.with_traceback(None) is error, str(error), error.__notes__)
