# Covers: stdlib.xmlrpc.client.DateTime stdlib.datetime.datetime
# Calls: stdlib.xmlrpc.client.DateTime.make_comparable
import xmlrpc.client as rpc
import datetime

stamp = rpc.DateTime('20230708T12:23:34')
for other in (rpc.DateTime('20230101T01:02:03'), datetime.datetime(2001, 2, 3, 10, 20, 30), 'short'):
    print(stamp.make_comparable(other), stamp > other)
left, right = stamp.make_comparable(12)
print(left is stamp, right is NotImplemented)
