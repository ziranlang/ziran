# Covers: stdlib.calendar stdlib.keyword stdlib.html stdlib.genericpath stdlib.stat stdlib._stat stdlib.calendar.isleap stdlib.calendar.leapdays stdlib.calendar.monthcalendar stdlib.calendar.monthrange stdlib.calendar.weekday stdlib.keyword.iskeyword stdlib.keyword.issoftkeyword stdlib.keyword.kwlist stdlib.keyword.softkwlist stdlib.html.escape stdlib.genericpath.commonprefix
import calendar
import keyword
import html
import genericpath
import stat
import _stat

print(calendar.isleap(1900), calendar.isleap(2000), calendar.leapdays(1899, 2026))
first, days = calendar.monthrange(2024, 2)
print(calendar.weekday(2024, 2, 29), first, days)
print(calendar.monthcalendar(2026, 12))
print(keyword.iskeyword('await'), keyword.iskeyword('match'), keyword.issoftkeyword('type'))
print(len(keyword.kwlist), keyword.softkwlist)
print(html.escape('"<α> & \'foo\''), html.escape('"<α>"', quote=False))
print(genericpath.commonprefix(['/one/two', '/one/three', '/one/tuesday']))
mode = stat.S_IFDIR | 0o1755
print(stat.filemode(mode), stat.S_ISDIR(mode), _stat.S_ISREG(mode), _stat.S_IMODE(mode))
