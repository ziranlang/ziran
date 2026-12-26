import time

for stamp in (0, -1, 951782400, 2147483648):
    fields = time.gmtime(stamp)
    print(fields.count(0), fields.index(fields.tm_year), fields.index(fields.tm_yday))
