import calendar

try:
    calendar.setfirstweekday(7)
except calendar.IllegalWeekdayError as error:
    print(error.weekday, str(error))
try:
    calendar.monthrange(2024, 13)
except calendar.IllegalMonthError as error:
    print(error.month, str(error))
c = calendar.TextCalendar(calendar.Day.SUNDAY)
print(c.formatmonth(2024, calendar.Month.FEBRUARY, w=3))
try:
    c.formatmonth(2024, 1, themonth=2)
except TypeError:
    print('duplicate argument')
try:
    c.monthdayscalendar(2024)
except TypeError:
    print('missing month')
try:
    c.yeardayscalendar(2024, width=0)
except ValueError:
    print('zero width')
days = c.itermonthdays(2024, 2)
print(next(days), list(days), list(days))

for width in [-10, -3, -2, -1, 0, 1, 3, 9]:
    print(repr(calendar.TextCalendar().formatweekday(2, width)))
