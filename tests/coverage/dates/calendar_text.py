import calendar

for c in [calendar.TextCalendar(6), calendar.LocaleTextCalendar(1, 'es_PY.utf8')]:
    week = c.monthdays2calendar(2024, 2)[0]
    print(c.formatday(3, 1, 5), c.formatday(0, 1, 2))
    print(c.formatweekday(2, 9), c.formatweekheader(2))
    print(c.formatweek(week, 3), c.formatmonthname(2024, 3, 24, False))
    print(c.formatmonth(2024, 2, 4, 2))
    print(c.formatyear(2025, 3, 1, 3, 5))
    c.prweek(week, 4)
    c.prmonth(2025, 6)
    c.pryear(2024)
