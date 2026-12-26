# Covers: stdlib.xmlrpc stdlib.datetime stdlib.io
# Calls: stdlib.datetime.datetime stdlib.xmlrpc.client.Binary stdlib.xmlrpc.client.Binary.encode stdlib.xmlrpc.client.DateTime stdlib.xmlrpc.client.DateTime.encode stdlib.xmlrpc.client.DateTime.timetuple stdlib.xmlrpc.client.dumps stdlib.xmlrpc.client.loads
from xmlrpc.client import DateTime, Binary, dumps, loads
from datetime import datetime
from io import StringIO

stamp = DateTime('20010203T04:05:06')
print(str(stamp),stamp.timetuple()[:6],stamp == DateTime(datetime(2001,2,3,4,5,6)))
b = Binary(bytearray(b'\xff\x00abc'))
print(b.data, str(b), b == b'\xff\x00abc')
s = StringIO()
stamp.encode(s)
b.encode(s)
print(s.getvalue())
text = dumps((stamp,datetime(2024,2,29,18,45,59,999999),b,b'',bytes(range(100))), 'test')
print(text)
for use, builtin in [(False,False),(True,False),(False,True)]:
    values, method = loads(text.encode(),use_datetime=use,use_builtin_types=builtin)
    print(method,str(values[0]),str(values[1]),type(values[2]).__name__)
    for item in values[2:]: print(item if builtin else item.data)
