# Covers: stdlib.xmlrpc stdlib.datetime
from xmlrpc.client import DateTime,dumps,loads
from datetime import datetime

for stamp in [-1.25,1,946684800,1591585200,1700000000.5]:
    value=DateTime(stamp)
    print(str(value),value.value,loads(dumps((value,)),use_datetime=True)[0][0].isoformat())
for t in [(1,2,3,4,5,6,0,0,-1), (1999,12,31,23,59,59), datetime(2001,2,3,4,5,6)]:
    print(str(DateTime(t)))
print(DateTime('20010203T04:05:06')==None, DateTime('20010203T04:05:06')==1)
