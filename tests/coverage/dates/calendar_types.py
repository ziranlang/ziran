import calendar

days = [
    calendar.MONDAY, calendar.TUESDAY, calendar.WEDNESDAY,
    calendar.THURSDAY, calendar.FRIDAY, calendar.SATURDAY, calendar.SUNDAY,
]
for day in days:
    print(day is getattr(calendar.Day, day.name), isinstance(day, int))
    print(day, repr(day), day.name, day.value, calendar.Day(day.value) is day)
    print(day.as_integer_ratio(), day.bit_count(), day.bit_length(), day.conjugate())
    print(day.denominator, day.imag, day.is_integer(), day.numerator, day.real)
    data = day.to_bytes(2, 'little')
    print(data, calendar.Day.from_bytes(data, 'little') is day)

months = [
    calendar.JANUARY, calendar.FEBRUARY, calendar.MARCH,
    calendar.APRIL, calendar.MAY, calendar.JUNE,
    calendar.JULY, calendar.AUGUST, calendar.SEPTEMBER,
    calendar.OCTOBER, calendar.NOVEMBER, calendar.DECEMBER,
]
for month in months:
    print(month is getattr(calendar.Month, month.name), isinstance(month, int))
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

print(calendar.MONDAY is calendar.Day.MONDAY, isinstance(calendar.Day.MONDAY, int))
print(issubclass(calendar.Day, int), issubclass(calendar.Month, int))
a, b = calendar.WEDNESDAY, calendar.MAY
print(a * b, 3 * a, b / a, b // a, b % a, divmod(11, b), a ** b)
print(a << 2, 32 >> b, a | b, a & b, a ^ b, ~a, -b, +a, abs(a), round(b))
print(a < b, b >= 5, 2 <= a, a == 2, b + 0.5, 2 ** 64 + a)
