import calendar

for c in [
    calendar.Calendar(firstweekday=6),
    calendar.TextCalendar(6),
    calendar.HTMLCalendar(6),
    calendar.LocaleTextCalendar(6, "C"),
    calendar.LocaleHTMLCalendar(6, "C"),
]:
    print(c.firstweekday, c.getfirstweekday(), list(c.iterweekdays()))
    for first in [9, -1, calendar.MONDAY]:
        c.firstweekday = first
        print(c.firstweekday, c.getfirstweekday(), list(c.iterweekdays()))
    c.setfirstweekday(9)
    print(c.firstweekday, c.getfirstweekday(), list(c.iterweekdays()))
    print(list(c.itermonthdays(2024, 2)))
    print(list(c.itermonthdays2(2024, 2)))
    print(list(c.itermonthdays3(2023, 1)))
    print(list(c.itermonthdays4(2024, 12)))
    print(list(c.itermonthdates(2024, 2)))
    print(c.monthdayscalendar(1900, 2))
    print(c.monthdays2calendar(2000, 2))
    print(c.monthdatescalendar(2025, 1))
    print(c.yeardayscalendar(2024, 5))
    print(c.yeardays2calendar(2024, 4))
    print(c.yeardatescalendar(2024, 3))
