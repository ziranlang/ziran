import calendar

for c in [calendar.HTMLCalendar(6), calendar.LocaleHTMLCalendar(2, 'es_PY.utf8')]:
    print(c.cssclass_month, c.cssclass_month_head, c.cssclass_noday)
    print(c.cssclass_year, c.cssclass_year_head, c.cssclasses, c.cssclasses_weekday_head)
    print(c.formatday(0, 4), c.formatday(29, 3), c.formatweekday(2))
    print(c.formatweekheader(), c.formatweek(c.monthdays2calendar(2024, 2)[0]))
    print(c.formatmonthname(2024, 2, False))
    print(c.formatmonth(2024, 2))
    print(c.formatyear(2025, 5))
    print(c.formatyearpage(2024, 3, None).decode('utf-8'))
    print(c.formatyearpage(2024, width=4, css='días.css', encoding='ascii').decode('ascii'))
