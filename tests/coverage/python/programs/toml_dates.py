# Covers: stdlib.tomllib
# Calls: stdlib.datetime.date.isoformat stdlib.datetime.datetime.isoformat stdlib.datetime.time.isoformat stdlib.tomllib.loads
import tomllib

values = tomllib.loads('''date = 2024-02-29
time = 07:03:02.123456789
local = 1979-05-27 07:32:00.1
utc = 1979-05-27T07:32:00Z
west = 1979-05-27t07:32:00-07:30
east = 2000-01-01T00:00:00.600+05:30
''')
for key, value in values.items():
    print(key, value.isoformat())
