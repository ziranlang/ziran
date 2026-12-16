# Covers: stdlib.time
import time

for stamp in [0, 946684800, 1609459200, 1672531200, 1704067200, 1735516800]:
    t = time.gmtime(stamp)
    print(time.strftime('%a %A %b %B %d %e %Y %y %I %p %H %M %S %%', t))
    print(time.strftime('%j %w %u %W %U %G-W%V-%u %F %T %R %D', t))
    print(time.strftime('%c | %x | %X', t))
