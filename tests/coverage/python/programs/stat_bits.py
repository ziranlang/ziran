# Covers: stdlib.stat stdlib._stat stdlib.stat.FILE_ATTRIBUTE_ARCHIVE stdlib.stat.FILE_ATTRIBUTE_COMPRESSED stdlib.stat.FILE_ATTRIBUTE_DEVICE stdlib.stat.FILE_ATTRIBUTE_DIRECTORY stdlib.stat.FILE_ATTRIBUTE_ENCRYPTED stdlib.stat.FILE_ATTRIBUTE_HIDDEN stdlib.stat.FILE_ATTRIBUTE_INTEGRITY_STREAM stdlib.stat.FILE_ATTRIBUTE_NORMAL stdlib.stat.FILE_ATTRIBUTE_NOT_CONTENT_INDEXED stdlib.stat.FILE_ATTRIBUTE_NO_SCRUB_DATA stdlib.stat.FILE_ATTRIBUTE_OFFLINE stdlib.stat.FILE_ATTRIBUTE_READONLY stdlib.stat.FILE_ATTRIBUTE_REPARSE_POINT stdlib.stat.FILE_ATTRIBUTE_SPARSE_FILE stdlib.stat.FILE_ATTRIBUTE_SYSTEM stdlib.stat.FILE_ATTRIBUTE_TEMPORARY stdlib.stat.FILE_ATTRIBUTE_VIRTUAL stdlib.stat.SF_APPEND stdlib.stat.SF_ARCHIVED stdlib.stat.SF_DATALESS stdlib.stat.SF_FIRMLINK stdlib.stat.SF_IMMUTABLE stdlib.stat.SF_NOUNLINK stdlib.stat.SF_RESTRICTED stdlib.stat.SF_SETTABLE stdlib.stat.SF_SNAPSHOT stdlib.stat.ST_ATIME stdlib.stat.ST_CTIME stdlib.stat.ST_DEV stdlib.stat.ST_GID stdlib.stat.ST_INO stdlib.stat.ST_MODE stdlib.stat.ST_MTIME stdlib.stat.ST_NLINK stdlib.stat.ST_SIZE stdlib.stat.ST_UID stdlib.stat.S_ENFMT stdlib.stat.S_IEXEC stdlib.stat.S_IFBLK stdlib.stat.S_IFCHR stdlib.stat.S_IFDIR stdlib.stat.S_IFDOOR stdlib.stat.S_IFIFO stdlib.stat.S_IFLNK stdlib.stat.S_IFMT stdlib.stat.S_IFPORT stdlib.stat.S_IFREG stdlib.stat.S_IFSOCK stdlib.stat.S_IFWHT stdlib.stat.S_IMODE stdlib.stat.S_IREAD stdlib.stat.S_IRGRP stdlib.stat.S_IROTH stdlib.stat.S_IRUSR stdlib.stat.S_IRWXG stdlib.stat.S_IRWXO stdlib.stat.S_IRWXU stdlib.stat.S_ISBLK stdlib.stat.S_ISCHR stdlib.stat.S_ISDIR stdlib.stat.S_ISDOOR stdlib.stat.S_ISFIFO stdlib.stat.S_ISGID stdlib.stat.S_ISLNK stdlib.stat.S_ISPORT stdlib.stat.S_ISREG stdlib.stat.S_ISSOCK stdlib.stat.S_ISUID stdlib.stat.S_ISVTX stdlib.stat.S_ISWHT stdlib.stat.S_IWGRP stdlib.stat.S_IWOTH stdlib.stat.S_IWRITE stdlib.stat.S_IWUSR stdlib.stat.S_IXGRP stdlib.stat.S_IXOTH stdlib.stat.S_IXUSR stdlib.stat.UF_APPEND stdlib.stat.UF_COMPRESSED stdlib.stat.UF_DATAVAULT stdlib.stat.UF_HIDDEN stdlib.stat.UF_IMMUTABLE stdlib.stat.UF_NODUMP stdlib.stat.UF_NOUNLINK stdlib.stat.UF_OPAQUE stdlib.stat.UF_SETTABLE stdlib.stat.UF_TRACKED stdlib.stat.filemode
import stat
import _stat
from _stat import *

print(stat.__name__, _stat.__name__, stat is _stat, hasattr(stat, '__all__'), hasattr(_stat, '__all__'))
print(hasattr(_stat, 'SF_RESTRICTED'), hasattr(_stat, 'FILE_ATTRIBUTE_DIRECTORY'))
print(S_ISFIFO(S_IFIFO), ST_SIZE, UF_HIDDEN, SF_ARCHIVED)
from stat import *
print(SF_RESTRICTED, FILE_ATTRIBUTE_DIRECTORY, S_ISFIFO(S_IFIFO))
try:
    from _stat import FILE_ATTRIBUTE_DIRECTORY
except ImportError:
    print('no Windows attributes on the accelerator')

# Decode a stat tuple with distinct values in every position.
record = (0o10640, 12, 23, 34, 45, 56, 67, 78, 89, 90)
print(stat.S_ISFIFO(record[0]), _stat.S_ISFIFO(record[0]), stat.filemode(record[0]))
print(record[stat.ST_MODE], record[stat.ST_INO], record[stat.ST_DEV], record[stat.ST_NLINK],
      record[stat.ST_UID], record[stat.ST_GID], record[stat.ST_SIZE], record[stat.ST_ATIME],
      record[stat.ST_MTIME], record[stat.ST_CTIME])

permissions = (stat.S_IRUSR | stat.S_IWUSR | stat.S_IXUSR, stat.S_IRWXG, stat.S_IRWXO,
               stat.S_IRWXU | stat.S_IRGRP | stat.S_IROTH,
               stat.S_IWGRP | stat.S_IWOTH | stat.S_IXGRP | stat.S_IXOTH,
               stat.S_ISUID | stat.S_ISGID | stat.S_ISVTX,
               stat.S_IREAD | stat.S_IWRITE | stat.S_IEXEC | stat.S_ENFMT, 0o7777)
for kind in (stat.S_IFBLK, stat.S_IFCHR, stat.S_IFDIR, stat.S_IFIFO, stat.S_IFLNK,
             stat.S_IFREG, stat.S_IFSOCK, stat.S_IFDOOR, stat.S_IFPORT, stat.S_IFWHT, 0o170000):
    for permission in permissions:
        mode = kind | permission
        print(stat.S_IFMT(mode), stat.S_IMODE(mode), stat.filemode(mode),
              stat.S_ISBLK(mode), stat.S_ISCHR(mode), stat.S_ISDIR(mode), stat.S_ISFIFO(mode),
              stat.S_ISLNK(mode), stat.S_ISREG(mode), stat.S_ISSOCK(mode),
              stat.S_ISDOOR(mode), stat.S_ISPORT(mode), stat.S_ISWHT(mode))

# Mask user and system flags separately, including the upper half of a 32-bit word.
for flag in (stat.SF_APPEND, stat.SF_ARCHIVED, stat.SF_DATALESS, stat.SF_FIRMLINK,
             stat.SF_IMMUTABLE, stat.SF_NOUNLINK, stat.SF_RESTRICTED, stat.SF_SNAPSHOT,
             stat.UF_APPEND, stat.UF_COMPRESSED, stat.UF_DATAVAULT, stat.UF_HIDDEN,
             stat.UF_IMMUTABLE, stat.UF_NODUMP, stat.UF_NOUNLINK, stat.UF_OPAQUE,
             stat.UF_TRACKED, 0xffffffff):
    print(flag, flag & stat.SF_SETTABLE, flag & stat.UF_SETTABLE)

attributes = stat.FILE_ATTRIBUTE_HIDDEN | stat.FILE_ATTRIBUTE_DIRECTORY | stat.FILE_ATTRIBUTE_OFFLINE
for flag in (
    stat.FILE_ATTRIBUTE_ARCHIVE, stat.FILE_ATTRIBUTE_COMPRESSED, stat.FILE_ATTRIBUTE_DEVICE,
    stat.FILE_ATTRIBUTE_DIRECTORY, stat.FILE_ATTRIBUTE_ENCRYPTED,
    stat.FILE_ATTRIBUTE_HIDDEN, stat.FILE_ATTRIBUTE_INTEGRITY_STREAM,
    stat.FILE_ATTRIBUTE_NORMAL, stat.FILE_ATTRIBUTE_NOT_CONTENT_INDEXED,
    stat.FILE_ATTRIBUTE_NO_SCRUB_DATA, stat.FILE_ATTRIBUTE_OFFLINE,
    stat.FILE_ATTRIBUTE_READONLY, stat.FILE_ATTRIBUTE_REPARSE_POINT,
    stat.FILE_ATTRIBUTE_SPARSE_FILE, stat.FILE_ATTRIBUTE_SYSTEM,
    stat.FILE_ATTRIBUTE_TEMPORARY, stat.FILE_ATTRIBUTE_VIRTUAL,
):
    print(flag, attributes & flag, attributes | flag)
