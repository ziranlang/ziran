# Covers: stdlib.xmlrpc stdlib.xmlrpc.client.MAXINT stdlib.xmlrpc.client.MININT
from xmlrpc.client import dumps,MININT,MAXINT

a=[]
a.append(a)
b={}
b['x']=b
for args in [(MININT,MAXINT), (MININT-1,), (MAXINT+1,), (None,), ({3:1},), [1], (a,), (b,)]:
    try:
        print(dumps(args))
    except (OverflowError,TypeError,AssertionError) as e:
        print(type(e).__name__,str(e))
try:
    dumps((),methodresponse=True)
except AssertionError as e:
    print(str(e))
