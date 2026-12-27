# Covers: stdlib.time.struct_time.n_fields stdlib.time.struct_time.n_sequence_fields stdlib.time.struct_time.n_unnamed_fields
# Reads: stdlib.time.struct_time.tm_gmtoff stdlib.time.struct_time.tm_hour stdlib.time.struct_time.tm_isdst stdlib.time.struct_time.tm_mday stdlib.time.struct_time.tm_min stdlib.time.struct_time.tm_mon stdlib.time.struct_time.tm_sec stdlib.time.struct_time.tm_wday stdlib.time.struct_time.tm_yday stdlib.time.struct_time.tm_year stdlib.time.struct_time.tm_zone
import time

print(time.struct_time.n_fields, time.struct_time.n_sequence_fields, time.struct_time.n_unnamed_fields)
parts = (2000, 2, 29, 12, 1, 2, 1, 60, 0)
for record in (time.struct_time(parts), time.struct_time(parts + ('EAST', 16200)),
               time.struct_time(parts, {'tm_zone': 'WEST', 'tm_gmtoff': -7200})):
    print(record.tm_year, record.tm_mon, record.tm_mday, record.tm_hour, record.tm_min, record.tm_sec)
    print(record.tm_wday, record.tm_yday, record.tm_isdst, record.tm_zone, record.tm_gmtoff)
    print(len(record), tuple(record))
