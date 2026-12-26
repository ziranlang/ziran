import pendulum as p

zones = p.timezones()
print('America/New_York' in zones, 'Europe/Paris' in zones, 'UTC' in zones, 'Invalid' in zones)
ny = p.timezone('America/New_York')
print(p.timezone('utc').name, p.timezone(-12600).name)
for month in [1, 7]:
    dt = p.datetime(2024, month, 5, 12, 15, tz='UTC')
    local = dt.in_timezone(ny)
    print(local.isoformat(), local.timezone_name, int(local.dst().total_seconds()), local.is_dst())
    print(local.astimezone(p.timezone('Asia/Kathmandu')).isoformat())
    print(local.in_tz(5.5).isoformat())
for hour in [5, 6]:
    repeated = p.datetime(2024, 11, 3, hour, 30, tz='UTC').in_tz('America/New_York')
    print(repeated.isoformat(), repeated.fold, repeated.is_dst())
print(p.naive(2024, 3, 10, 2, 30).in_tz(ny).isoformat())
original = p.local_timezone()
p.set_local_timezone(ny)
print(p.local_timezone().name, local.is_local(), dt.is_local())
p.set_local_timezone()
with p.test_local_timezone(p.timezone('Europe/Paris')):
    print(p.local_timezone().name, dt.in_tz('local').isoformat())
print(p.local_timezone().name == original.name)
print('US/Eastern' in zones, 'Etc/GMT+3' in zones, 'Asia/Kathmandu' in zones)
base = p.datetime(2024, 1, 15)
print(base.dst(), base.is_dst(), base.tz is p.timezone('UTC'))
print(p.UTC.name, p.timezone('UTC') is p.UTC)
print(p.timezone(name=5400).name, p.timezone('UTC').dst(None))
print(p.local_timezone().name, base.astimezone().isoformat())
