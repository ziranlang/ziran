# Covers: stdlib.xmlrpc.client.datetime stdlib.xmlrpc.client.datetime.astimezone stdlib.xmlrpc.client.datetime.combine stdlib.xmlrpc.client.datetime.ctime stdlib.xmlrpc.client.datetime.date stdlib.xmlrpc.client.datetime.day stdlib.xmlrpc.client.datetime.dst stdlib.xmlrpc.client.datetime.fold stdlib.xmlrpc.client.datetime.fromisocalendar stdlib.xmlrpc.client.datetime.fromisoformat stdlib.xmlrpc.client.datetime.fromordinal stdlib.xmlrpc.client.datetime.fromtimestamp stdlib.xmlrpc.client.datetime.hour stdlib.xmlrpc.client.datetime.isocalendar stdlib.xmlrpc.client.datetime.isoformat stdlib.xmlrpc.client.datetime.isoweekday stdlib.xmlrpc.client.datetime.max stdlib.xmlrpc.client.datetime.microsecond stdlib.xmlrpc.client.datetime.min stdlib.xmlrpc.client.datetime.minute stdlib.xmlrpc.client.datetime.month stdlib.xmlrpc.client.datetime.now stdlib.xmlrpc.client.datetime.replace stdlib.xmlrpc.client.datetime.resolution stdlib.xmlrpc.client.datetime.second stdlib.xmlrpc.client.datetime.strftime stdlib.xmlrpc.client.datetime.strptime stdlib.xmlrpc.client.datetime.time stdlib.xmlrpc.client.datetime.timestamp stdlib.xmlrpc.client.datetime.timetuple stdlib.xmlrpc.client.datetime.timetz stdlib.xmlrpc.client.datetime.today stdlib.xmlrpc.client.datetime.toordinal stdlib.xmlrpc.client.datetime.tzinfo stdlib.xmlrpc.client.datetime.tzname stdlib.xmlrpc.client.datetime.utcfromtimestamp stdlib.xmlrpc.client.datetime.utcnow stdlib.xmlrpc.client.datetime.utcoffset stdlib.xmlrpc.client.datetime.utctimetuple stdlib.xmlrpc.client.datetime.weekday stdlib.xmlrpc.client.datetime.year
import xmlrpc.client as rpc
from datetime import datetime, timezone

print(rpc.datetime is datetime, rpc.datetime.min, rpc.datetime.max, rpc.datetime.resolution)
v = rpc.datetime.fromisoformat('2024-02-29T20:45:39.012345+00:00')
print(rpc.datetime.date(v), rpc.datetime.time(v), rpc.datetime.timetz(v))
print(rpc.datetime.combine(v.date(), v.timetz()) == v, rpc.datetime.isoformat(v))
print(rpc.datetime.ctime(v), rpc.datetime.strftime(v, '%Y-%m-%d %H:%M:%S'))
print(rpc.datetime.strptime('2024-02-29', '%Y-%m-%d'), rpc.datetime.replace(v, hour=13))
print(rpc.datetime.fromordinal(rpc.datetime.toordinal(v)), rpc.datetime.fromisocalendar(2024, 9, 4))
print(rpc.datetime.weekday(v), rpc.datetime.isoweekday(v), tuple(rpc.datetime.isocalendar(v)))
print(rpc.datetime.tzname(v), rpc.datetime.utcoffset(v), rpc.datetime.dst(v), rpc.datetime.astimezone(v, timezone.utc))
print(tuple(rpc.datetime.timetuple(v)), tuple(rpc.datetime.utctimetuple(v)))
print(rpc.datetime.timestamp(v), rpc.datetime.fromtimestamp(0, timezone.utc), rpc.datetime.utcfromtimestamp(3600))
print(rpc.datetime.year.__get__(v), rpc.datetime.month.__get__(v), rpc.datetime.day.__get__(v))
print(rpc.datetime.hour.__get__(v), rpc.datetime.minute.__get__(v), rpc.datetime.second.__get__(v))
print(rpc.datetime.microsecond.__get__(v), rpc.datetime.tzinfo.__get__(v), rpc.datetime.fold.__get__(v))
print(isinstance(rpc.datetime.now(timezone.utc), datetime), isinstance(rpc.datetime.today(), datetime),
      isinstance(rpc.datetime.utcnow(), datetime))
