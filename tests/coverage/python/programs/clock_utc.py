# Covers: stdlib.time
# Calls: stdlib.time.asctime stdlib.time.gmtime stdlib.time.time_ns
import time

for stamp in [-2208988800, -86401, -1.01, -0.01, 0, 1.25, 951827696, 1709251199, 2147483648, 4107542400]:
    t = time.gmtime(stamp)
    print(t, t.tm_zone, t.tm_gmtoff, time.asctime(t))
    print(time.strftime('%Y-%m-%d %H:%M:%S %a %j %w %u %z %Z', t))
print(time.time() > 0, time.time_ns() > 0, time.gmtime().tm_year >= 1970)
