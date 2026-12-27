# Covers: stdlib.gettext stdlib.io stdlib.struct stdlib.gettext.GNUTranslations.LE_MAGIC
import gettext
from io import BytesIO
from struct import pack

magic=gettext.GNUTranslations.LE_MAGIC
for header in [(1,0,0,0,0),(magic,2<<16,0,0,0),(magic,0,1,20,28)]:
    data=pack('<9I',*header,1,0,3,1200)
    try:
        gettext.GNUTranslations(BytesIO(data))
    except OSError as e:
        print(e.errno, e.strerror, e.filename, str(e))
for f in ['n==1?0:1','((n>>1))','n+0 1','()','('*21+'n'+')'*21,'n+(1/0)']:
    try:
        print(gettext.c2py(f)(4))
    except (ValueError,ZeroDivisionError) as e:
        print(type(e).__name__,str(e))
