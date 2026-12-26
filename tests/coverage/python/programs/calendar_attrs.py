# Covers: stdlib.calendar
# Reads: stdlib.calendar.Calendar.firstweekday stdlib.calendar.HTMLCalendar.firstweekday stdlib.calendar.LocaleHTMLCalendar.firstweekday stdlib.calendar.LocaleTextCalendar.firstweekday stdlib.calendar.TextCalendar.firstweekday
import calendar as c

for cal in (c.Calendar(), c.TextCalendar(), c.HTMLCalendar(),
            c.LocaleTextCalendar(locale='C'), c.LocaleHTMLCalendar(locale='C')):
    print(cal.firstweekday)
    cal.firstweekday = 10
    print(cal.firstweekday)
