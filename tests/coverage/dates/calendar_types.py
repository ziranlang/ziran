import calendar

for day in [
    calendar.Day.MONDAY, calendar.Day.TUESDAY, calendar.Day.WEDNESDAY,
    calendar.Day.THURSDAY, calendar.Day.FRIDAY, calendar.Day.SATURDAY, calendar.Day.SUNDAY,
]:
    print(day, repr(day), day.name, day.value, calendar.Day(day.value) is day)
    print(day.as_integer_ratio(), day.bit_count(), day.bit_length(), day.conjugate())
    print(day.denominator, day.imag, day.is_integer(), day.numerator, day.real)
    data = day.to_bytes(2, 'little')
    print(data, calendar.Day.from_bytes(data, 'little') is day)

for month in [
    calendar.Month.JANUARY, calendar.Month.FEBRUARY, calendar.Month.MARCH,
    calendar.Month.APRIL, calendar.Month.MAY, calendar.Month.JUNE,
    calendar.Month.JULY, calendar.Month.AUGUST, calendar.Month.SEPTEMBER,
    calendar.Month.OCTOBER, calendar.Month.NOVEMBER, calendar.Month.DECEMBER,
]:
    print(month, repr(month), month.name, month.value, calendar.Month(month.value) is month)
    print(month.as_integer_ratio(), month.bit_count(), month.bit_length(), month.conjugate())
    print(month.denominator, month.imag, month.is_integer(), month.numerator, month.real)
    data = month.to_bytes()
    print(data, calendar.Month.from_bytes(data) is month)

for cls, invalid in [(calendar.Day, 7), (calendar.Month, 0)]:
    try:
        cls(invalid)
    except ValueError as exc:
        print(str(exc))
    try:
        cls.from_bytes(b'\xff', signed=True)
    except ValueError as exc:
        print(str(exc))

print(list(calendar.Day), len(calendar.Month))
print(calendar.monthrange(2024, calendar.Month.FEBRUARY))
print(calendar.Day.SUNDAY == 6, int(calendar.Month.MAY), bool(calendar.Day.MONDAY))
print(calendar.Day.SATURDAY + 1, 1 + calendar.Month.MARCH)
print(calendar.Day.from_bytes([]), calendar.Month.from_bytes([0, 12], byteorder='big'))
