# Covers: stdlib.calendar
# Calls: stdlib.calendar.HTMLCalendar stdlib.calendar.HTMLCalendar.formatday stdlib.calendar.HTMLCalendar.formatmonth stdlib.calendar.HTMLCalendar.formatmonthname stdlib.calendar.HTMLCalendar.formatweek stdlib.calendar.HTMLCalendar.formatweekday stdlib.calendar.HTMLCalendar.formatweekheader stdlib.calendar.HTMLCalendar.formatyear stdlib.calendar.HTMLCalendar.formatyearpage stdlib.calendar.LocaleHTMLCalendar stdlib.calendar.LocaleHTMLCalendar.formatday stdlib.calendar.LocaleHTMLCalendar.formatmonth stdlib.calendar.LocaleHTMLCalendar.formatmonthname stdlib.calendar.LocaleHTMLCalendar.formatweek stdlib.calendar.LocaleHTMLCalendar.formatweekday stdlib.calendar.LocaleHTMLCalendar.formatweekheader stdlib.calendar.LocaleHTMLCalendar.formatyear stdlib.calendar.LocaleHTMLCalendar.formatyearpage stdlib.calendar.LocaleTextCalendar stdlib.calendar.LocaleTextCalendar.formatday stdlib.calendar.LocaleTextCalendar.formatmonth stdlib.calendar.LocaleTextCalendar.formatmonthname stdlib.calendar.LocaleTextCalendar.formatweek stdlib.calendar.LocaleTextCalendar.formatweekday stdlib.calendar.LocaleTextCalendar.formatweekheader stdlib.calendar.LocaleTextCalendar.formatyear stdlib.calendar.LocaleTextCalendar.prmonth stdlib.calendar.LocaleTextCalendar.prweek stdlib.calendar.LocaleTextCalendar.pryear stdlib.calendar.TextCalendar stdlib.calendar.TextCalendar.formatday stdlib.calendar.TextCalendar.formatmonth stdlib.calendar.TextCalendar.formatmonthname stdlib.calendar.TextCalendar.formatweek stdlib.calendar.TextCalendar.formatweekday stdlib.calendar.TextCalendar.formatweekheader stdlib.calendar.TextCalendar.formatyear stdlib.calendar.TextCalendar.prmonth stdlib.calendar.TextCalendar.prweek stdlib.calendar.TextCalendar.pryear stdlib.calendar.calendar stdlib.calendar.firstweekday stdlib.calendar.month stdlib.calendar.prcal stdlib.calendar.prmonth stdlib.calendar.setfirstweekday stdlib.calendar.timegm stdlib.calendar.weekheader
import calendar as c


def inspect_year(text):
    print(len(text), text[:80], text[-80:], text.count('29'), text.count('2024'))


for cal in (c.TextCalendar(6), c.LocaleTextCalendar(6, 'C')):
    print(cal.formatday(0, 1, 4), cal.formatday(29, 3, 4))
    print(cal.formatweekday(0, 6), cal.formatweekheader(3))
    week = [(day, day % 7) for day in range(7)]
    print(cal.formatweek(week, 3), cal.formatmonthname(2024, 2, 23, True))
    print(cal.formatmonth(2024, 2))
    inspect_year(cal.formatyear(2024))
    cal.prweek(week, 2)
    cal.prmonth(2024, 2)
    cal.pryear(2024)
for cal in (c.HTMLCalendar(6), c.LocaleHTMLCalendar(6, 'C')):
    print(cal.formatday(0, 1), cal.formatday(29, 3))
    print(cal.formatweekday(0), cal.formatweekheader())
    print(cal.formatweek(week), cal.formatmonthname(2024, 2))
    print(cal.formatmonth(2024, 2))
    inspect_year(cal.formatyear(2024))
    page = cal.formatyearpage(2024)
    print(len(page), page[:70], page[-70:])
c.setfirstweekday(6)
print(c.firstweekday(), c.weekheader(3), c.month(2024, 2))
inspect_year(c.calendar(2024))
c.prmonth(2024, 2)
c.prcal(2024)
print(c.timegm((2000, 2, 29, 12, 30, 1)))
