# Covers: stdlib.os.sched_param stdlib.os.sched_param.n_fields stdlib.os.sched_param.n_sequence_fields stdlib.os.sched_param.n_unnamed_fields stdlib.os.stat_result stdlib.os.stat_result.n_fields stdlib.os.stat_result.n_sequence_fields stdlib.os.stat_result.n_unnamed_fields stdlib.os.statvfs_result stdlib.os.statvfs_result.n_fields stdlib.os.statvfs_result.n_sequence_fields stdlib.os.statvfs_result.n_unnamed_fields stdlib.os.terminal_size stdlib.os.terminal_size.n_fields stdlib.os.terminal_size.n_sequence_fields stdlib.os.terminal_size.n_unnamed_fields stdlib.os.times_result stdlib.os.times_result.n_fields stdlib.os.times_result.n_sequence_fields stdlib.os.times_result.n_unnamed_fields stdlib.os.uname_result stdlib.os.uname_result.n_fields stdlib.os.uname_result.n_sequence_fields stdlib.os.uname_result.n_unnamed_fields
# Reads: stdlib.os.sched_param.sched_priority stdlib.os.stat_result.st_atime stdlib.os.stat_result.st_atime_ns stdlib.os.stat_result.st_blksize stdlib.os.stat_result.st_blocks stdlib.os.stat_result.st_ctime stdlib.os.stat_result.st_ctime_ns stdlib.os.stat_result.st_dev stdlib.os.stat_result.st_gid stdlib.os.stat_result.st_ino stdlib.os.stat_result.st_mode stdlib.os.stat_result.st_mtime stdlib.os.stat_result.st_mtime_ns stdlib.os.stat_result.st_nlink stdlib.os.stat_result.st_rdev stdlib.os.stat_result.st_size stdlib.os.stat_result.st_uid stdlib.os.statvfs_result.f_bavail stdlib.os.statvfs_result.f_bfree stdlib.os.statvfs_result.f_blocks stdlib.os.statvfs_result.f_bsize stdlib.os.statvfs_result.f_favail stdlib.os.statvfs_result.f_ffree stdlib.os.statvfs_result.f_files stdlib.os.statvfs_result.f_flag stdlib.os.statvfs_result.f_frsize stdlib.os.statvfs_result.f_fsid stdlib.os.statvfs_result.f_namemax stdlib.os.terminal_size.columns stdlib.os.terminal_size.lines stdlib.os.times_result.children_system stdlib.os.times_result.children_user stdlib.os.times_result.elapsed stdlib.os.times_result.system stdlib.os.times_result.user stdlib.os.uname_result.machine stdlib.os.uname_result.nodename stdlib.os.uname_result.release stdlib.os.uname_result.sysname stdlib.os.uname_result.version
import os

record = os.sched_param(11)
print(os.sched_param.n_fields, os.sched_param.n_sequence_fields, os.sched_param.n_unnamed_fields)
print(record, len(record), tuple(record))
print(record.sched_priority)
try:
    record.sched_priority = 7
except AttributeError as error:
    print(str(error))

record = os.terminal_size((0, 1))
print(os.terminal_size.n_fields, os.terminal_size.n_sequence_fields, os.terminal_size.n_unnamed_fields)
print(record, len(record), tuple(record))
print(record.columns, record.lines)
try:
    record.columns = 7
except AttributeError as error:
    print(str(error))

record = os.times_result((0.25, 0.5, 1, 2, 3))
print(os.times_result.n_fields, os.times_result.n_sequence_fields, os.times_result.n_unnamed_fields)
print(record, len(record), tuple(record))
print(record.user, record.system, record.children_user, record.children_system)
print(record.elapsed)
try:
    record.user = 7
except AttributeError as error:
    print(str(error))

record = os.uname_result(('Z', 'host', '1.0', 'v1', 'x86'))
print(os.uname_result.n_fields, os.uname_result.n_sequence_fields, os.uname_result.n_unnamed_fields)
print(record, len(record), tuple(record))
print(record.sysname, record.nodename, record.release, record.version)
print(record.machine)
try:
    record.sysname = 7
except AttributeError as error:
    print(str(error))

record = os.statvfs_result((0, 1, 2, 3, 4, 5, 6, 7, 8, 9))
print(os.statvfs_result.n_fields, os.statvfs_result.n_sequence_fields, os.statvfs_result.n_unnamed_fields)
print(record, len(record), tuple(record))
print(record.f_bsize, record.f_frsize, record.f_blocks, record.f_bfree)
print(record.f_bavail, record.f_files, record.f_ffree, record.f_favail)
print(record.f_flag, record.f_namemax, record.f_fsid)
try:
    record.f_bsize = 7
except AttributeError as error:
    print(str(error))

record = os.stat_result((0, 1, 2, 3, 4, 5, 6, 7, 8, 9))
print(os.stat_result.n_fields, os.stat_result.n_sequence_fields, os.stat_result.n_unnamed_fields)
print(record, len(record), tuple(record))
print(record.st_mode, record.st_ino, record.st_dev, record.st_nlink)
print(record.st_uid, record.st_gid, record.st_size, record.st_atime)
print(record.st_mtime, record.st_ctime, record.st_atime_ns, record.st_mtime_ns)
print(record.st_ctime_ns, record.st_blksize, record.st_blocks, record.st_rdev)
try:
    record.st_mode = 7
except AttributeError as error:
    print(str(error))

record = os.stat_result(tuple(range(19)))
print(record, record.st_atime, record.st_mtime, record.st_ctime)
print(record.st_atime_ns, record.st_mtime_ns, record.st_ctime_ns, record.st_blksize, record.st_blocks, record.st_rdev)
record = os.stat_result(tuple(range(10)), {'st_atime': 7.5, 'st_mtime_ns': 8000})
print(record.st_atime, record.st_mtime_ns, record[7], record[8])
record = os.statvfs_result(tuple(range(10)), {'f_fsid': 56})
print(record.f_fsid, len(record))
