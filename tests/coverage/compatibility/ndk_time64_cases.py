"""Independent Gregorian dates, explicit POSIX zones and storage contracts."""

from datetime import datetime, timedelta
import json

EPOCH = datetime(1970, 1, 1)
EASTERN = 'EST5EDT,M3.2.0/2,M11.1.0/2'
DAYS = 'Mon Tue Wed Thu Fri Sat Sun'.split()
MONTHS = 'Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec'.split()


def declarations():
    yield '#include <time64.h>'
    yield '''static int zone(const char *spec) {
        if (setenv("TZ",spec,1)) return 0;
        tzset();
        return 1;
    }
    static int fields(const struct tm *t,int year,int month,int day,int hour,int minute,int second,
                      int weekday,int yearday,int dst,long offset,const char *name) {
        return t && t->tm_year==year && t->tm_mon==month && t->tm_mday==day &&
            t->tm_hour==hour && t->tm_min==minute && t->tm_sec==second &&
            t->tm_wday==weekday && t->tm_yday==yearday && t->tm_isdst==dst &&
            t->tm_gmtoff==offset && t->tm_zone && !strcmp(t->tm_zone,name);
    }'''


def vectors():
    for stamp in (-62135596800, -11670998400, -2203891200, -2147483649, -2147483648,
                  -1, 0, 951827696, 2147483647, 2147483648, 2**32, 4107542400,
                  13574563200, 253402300799):
        yield stamp, 'UTC0', 'UTC', 0, 0
    yield -2147483649, 'NPT-5:45', 'NPT', 20700, 0
    yield 2147483648, 'NST3:30', 'NST', -12600, 0
    yield 4133980800, 'NST3:30', 'NST', -12600, 0
    yield 2208988800, EASTERN, 'EST', -18000, 0
    # LP32 tzcode's explicit transition table differs from the LP64 table.
    yield 2224713600, EASTERN, 'EST', -18000, 0
    yield 2091878895, EASTERN, 'EST', -18000, 0
    yield 2091878896, EASTERN, 'EDT', -14400, 1
    yield 2123328496, EASTERN, 'EDT', -14400, 1
    yield 2086072096, 'AAA0BBB,J2,J3', 'BBB', 3600, 1
    yield 2114380800, 'AEST-10AEDT,M10.1.0,M4.1.0/3', 'AEDT', 39600, 1


def checks():
    for stamp, spec, name, offset, dst in vectors():
        d = EPOCH + timedelta(seconds=stamp + offset)
        weekday, yearday = (d.weekday() + 1) % 7, (d - datetime(d.year, 1, 1)).days
        text = json.dumps(f'{DAYS[d.weekday()]} {MONTHS[d.month-1]} {d.day:2} '
                          f'{d.hour:02}:{d.minute:02}:{d.second:02} {d.year}\n')
        parts = f'{d.year-1900},{d.month-1},{d.day},{d.hour},{d.minute},{d.second},{weekday},{yearday}'
        setup = f'time64_t v={stamp}LL; int ready=zone("{spec}"); '
        init = (f'struct tm t={{0}}; t.tm_year={d.year-1900}; t.tm_mon={d.month-1}; t.tm_mday={d.day}; '
                f't.tm_hour={d.hour}; t.tm_min={d.minute}; t.tm_sec={d.second}; '
                f't.tm_yday={yearday}; t.tm_wday={weekday}; t.tm_isdst=-1; ')
        label = f'{stamp} {spec}'
        utc = spec == 'UTC0'
        for func in (['gmtime64', 'localtime64'] if utc else ['localtime64']):
            args = f'{parts},{dst},{offset},"{name}"'
            yield func, label, setup + f'ok=ready && fields({func}(&v),{args}) && v=={stamp}LL;'
            yield func+'_r', label, (setup + 'struct tm out={0}; '
                                     f'ok=ready && {func}_r(&v,&out)==&out && fields(&out,{args}) && v=={stamp}LL;')
        for func in (['asctime64', 'ctime64'] if utc else ['ctime64']):
            arg, prefix = ('&t', init) if func == 'asctime64' else ('&v', setup)
            condition = 'ready && ' if arg == '&v' else ''
            yield func, label, prefix + f'char *p={func}({arg}); ok={condition}p && !strcmp(p,{text});'
            yield func+'_r', label, (prefix + 'char buf[28]; memset(buf,35,sizeof buf); '
                                     f'ok={condition}{func}_r({arg},buf+1)==buf+1 && !strcmp(buf+1,{text}) && '
                                     'buf[0]==35 && buf[27]==35;')
        for func in (['timegm64', 'mktime64', 'timelocal64'] if utc else ['mktime64', 'timelocal64']):
            yield func, label, (setup + init + 'struct tm old; memcpy(&old,&t,sizeof t); '
                                f'ok=ready && {func}(&t)==v && !memcmp(&old,&t,sizeof t);')
    for field, value in [('tm_year', 8100), ('tm_mon', 12), ('tm_wday', -1)]:
        prefix = f'struct tm t={{0}}; t.{field}={value}; '
        yield 'asctime64', f'{field}={value}', prefix + 'ok=!asctime64(&t);'
        yield 'asctime64_r', f'{field}={value}', (prefix + 'char buf[26]="untouched"; '
                                                 'ok=!asctime64_r(&t,buf) && !strcmp(buf,"untouched");')
    for func in ('timegm64', 'mktime64', 'timelocal64'):
        yield func, '2038 minute carry', ('struct tm t={0}; t.tm_year=138; t.tm_mday=19; '
                                          't.tm_hour=2; t.tm_min=74; t.tm_sec=8; t.tm_isdst=-1; '
                                          f'ok=zone("UTC0") && {func}(&t)==2147483648LL && t.tm_min==74 && t.tm_hour==2;')
    yield 'localtime64', 'shared date storage', ('time64_t a=0,b=2147483648LL; struct tm *p=gmtime64(&a); '
                                                 'ok=zone("UTC0") && p && p->tm_year==70 && localtime64(&b)==p && p->tm_year==138;')
    yield 'ctime64', 'shared text storage', ('time64_t a=0,b=2147483648LL; char *p=asctime64(gmtime64(&a)); '
                                              'ok=zone("UTC0") && p && ctime64(&b)==p && !strcmp(p,"Tue Jan 19 03:14:08 2038\\n");')
