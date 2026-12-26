import pendulum as p
from pendulum import Formatter

f = Formatter()
d = p.date(2024, 3, 5)
print(d.to_formatted_date_string())
for x in [p.datetime(2024, 3, 5, 17, 4, 3, 123450), p.datetime(1999, 12, 31, 0, 7, tz='Asia/Kolkata')]:
    print(x.to_formatted_date_string(), x.to_day_datetime_string())
    print(x.to_atom_string(), x.to_cookie_string(), x.to_iso8601_string())
    print(x.to_rfc822_string(), x.to_rfc850_string(), x.to_rfc1036_string())
    print(x.to_rfc1123_string(), x.to_rfc2822_string(), x.to_rfc3339_string())
    print(x.to_rss_string(), x.to_w3c_string())
    print(f.format(x, 'dddd, MMMM D YYYY [at] h:mm:ss A SSS Z ZZ'))
    parts = f.parse('29/02/2024 11:05 PM', 'DD/MM/YYYY hh:mm A', x)
    print(parts['year'], parts['month'], parts['day'], parts['hour'], parts['minute'])
    print(f.parse('15:30', 'HH:mm', x)['year'])
print(p.from_format('2024-02-29T04:03:02.123', 'YYYY-MM-DDTHH:mm:ss.SSS').isoformat())
print(p.from_format('31 décembre 2020', 'D MMMM YYYY', locale='fr').isoformat())
print(p.get_locale(), f.format(d, 'dddd D MMMM', p.locale('es')))
p.set_locale('fr')
print(p.get_locale(), d.format('dddd D MMMM YYYY'))
p.set_locale('en')
