# Covers: stdlib.plistlib
import plistlib as pl

child = {'repeat':[1, 2, 3]}
obj = [child,child,{'repeat':[1,2,3]}]
obj.append(obj)
raw=pl.dumps(obj,fmt=pl.FMT_BINARY)
print(list(raw))
other=pl.loads(raw)
print(other[0] is other[1],other[0] is other[2], other[3] is other,other[0])
for x in [0, 1, 2**32, 2**63, 2**64-1]:
    uid=pl.UID(x)
    y=pl.loads(pl.dumps(uid,fmt=pl.FMT_BINARY))
    print(repr(uid),y.data,y==uid)
for x in [-2**63,-1,0,2**63,2**64-1]:
    for fmt in [pl.FMT_XML, pl.FMT_BINARY]:
        print(pl.loads(pl.dumps(x,fmt=fmt)))
