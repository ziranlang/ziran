import calendar

print(
    calendar.MONDAY,
    calendar.TUESDAY,
    calendar.WEDNESDAY,
    calendar.THURSDAY,
    calendar.FRIDAY,
    calendar.SATURDAY,
    calendar.SUNDAY,
)
print(
    calendar.JANUARY, calendar.FEBRUARY, calendar.MARCH, calendar.APRIL, calendar.MAY, calendar.JUNE
)
print(
    calendar.JULY,
    calendar.AUGUST,
    calendar.SEPTEMBER,
    calendar.OCTOBER,
    calendar.NOVEMBER,
    calendar.DECEMBER,
)
for first in [calendar.MONDAY, calendar.SUNDAY, calendar.WEDNESDAY]:
    calendar.setfirstweekday(first)
    print(calendar.firstweekday(), calendar.monthcalendar(2024, 2))
for date in [(1969, 12, 31, 23, 59, 59), (2000, 2, 29, 22, 14, 12), (2038, 1, 19, 3, 14, 8)]:
    print(calendar.timegm(date))
