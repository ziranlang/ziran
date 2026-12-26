# Covers: stdlib.plistlib stdlib.io
# Calls: stdlib.plistlib.load
import plistlib as pl
from io import BytesIO

obj = {'α': [True,False,42,0.25,'x<&>\r\n🍏',b'\0\xff'], 'data': bytes(range(87)), 'a': {'z':'', 'q': [], 'empty':{}}}
for sort in [False, True]:
    f=BytesIO()
    print(pl.dump(obj,f,sort_keys=sort))
    print(f.getvalue().decode())
    f.seek(0)
    print(pl.load(f),f.closed)
print(pl.loads('<plist><dict><key>n</key><integer>0xFF</integer></dict></plist>'))
print(pl.dumps({2:'skip','x':'a'},sort_keys=False,skipkeys=True))
