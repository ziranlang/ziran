# Covers: stdlib.plistlib stdlib.datetime stdlib.plistlib.FMT_BINARY stdlib.plistlib.FMT_XML
# Calls: stdlib.datetime.timezone
from datetime import datetime, timezone, timedelta
import plistlib

for dt in [datetime(2001,1,1),datetime(1999,12,31,23,59,59,250000),datetime(2024,2,29,12,30,45,123000,tzinfo=timezone(timedelta(hours=3)))]:
    for fmt in [plistlib.FMT_BINARY,plistlib.FMT_XML]:
        aware=dt.tzinfo is not None
        data=plistlib.dumps(dt,fmt=fmt,aware_datetime=aware)
        print(list(data) if fmt==plistlib.FMT_BINARY else data)
        print(plistlib.loads(data,aware_datetime=aware).isoformat())
