import calendar

print(list(calendar.day_name), list(calendar.day_abbr))
print(list(calendar.month_name), list(calendar.month_abbr))
calendar.setfirstweekday(6)
print(calendar.weekheader(3))
print(calendar.month(2024, 2))
print(calendar.calendar(2024))
calendar.prmonth(2023, 12)
calendar.prcal(2025, 3, 2, 4, 2)
