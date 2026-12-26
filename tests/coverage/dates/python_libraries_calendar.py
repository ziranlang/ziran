import pendulum as p

for year, month, day in [(1969, 12, 31), (2000, 2, 29), (2020, 12, 31), (2021, 1, 3), (2024, 3, 1)]:
    date = p.date(year, month, day)
    moment = p.datetime(year, month, day, 23, 59, 59, 750000)
    for value in [date, moment]:
        print(value.week_of_year, value.week_of_month, int(value.day_of_week), value.isocalendar()[1])
        print(value.is_long_year(), value.is_leap_year(), value.ctime(), value.timetuple()[7])
        print(value.is_same_day(value), value.is_same_day(value.add(days=1)))
        print(value.is_anniversary(value.add(years=1)), value.is_birthday(value.add(months=1)))
    print(moment.to_time_string(), moment.to_datetime_string(), moment.naive().isoformat())
    print(moment.int_timestamp, int(moment.float_timestamp * 4), moment.timezone_name)
    print(moment.offset, int(moment.offset_hours), moment.get_offset(), moment.is_utc())
    print(moment.tz is p.UTC, moment.timezone is p.UTC, moment.tzinfo is p.UTC)
    print(moment.utcoffset().days, moment.utctimetuple()[7], moment.timetz().isoformat())
