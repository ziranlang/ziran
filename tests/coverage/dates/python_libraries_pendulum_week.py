import pendulum as p
from pendulum import WeekDay

print(p.__version__, p.DAYS_PER_WEEK, p.HOURS_PER_DAY, p.MINUTES_PER_HOUR, p.MONTHS_PER_YEAR)
print(p.SECONDS_PER_DAY, p.SECONDS_PER_HOUR, p.SECONDS_PER_MINUTE, p.WEEKS_PER_YEAR,
      p.YEARS_PER_CENTURY, p.YEARS_PER_DECADE)
for day in [WeekDay.MONDAY, WeekDay.TUESDAY, WeekDay.WEDNESDAY, WeekDay.THURSDAY,
            WeekDay.FRIDAY, WeekDay.SATURDAY, WeekDay.SUNDAY]:
    print(day.name, day.value, day.as_integer_ratio(), day.bit_count(), day.bit_length(), day.conjugate())
    print(day.denominator, day.imag, day.is_integer(), day.numerator, day.real)
    data = day.to_bytes(2, 'little')
    print(data, WeekDay.from_bytes(data, 'little') is day)
p.week_starts_at(WeekDay.SUNDAY)
p.week_ends_at(WeekDay.SATURDAY)
for d in [p.date(2024, 3, 3), p.date(2024, 3, 4)]:
    print(d.start_of('week').isoformat(), d.end_of('week').isoformat())
p.week_starts_at(WeekDay.MONDAY)
p.week_ends_at(WeekDay.SUNDAY)
