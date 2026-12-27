"""C locale calendar parsing, field updates and first unconsumed bytes."""

import json


def declarations():
    yield '#include <time.h>'
    yield '#include <locale.h>'
    # Android's declaration redirects strptime_l to strptime. Require a real
    # reference to each exported function in the input object and linked ELF.
    yield '''#ifdef __ANDROID__
    extern char *call_parse_l(const char *,const char *,struct tm *,locale_t) __asm__("strptime_l");
    #else
    #define call_parse_l strptime_l
    #endif'''
    yield '''static int parse_time(int use_locale, const char *text, const char *fmt, int used,
                         int year, int mon, int day, int hour, int minute, int second,
                         int wday, int yday, int dst, long offset, const char *zone) {
        struct tm t={0}; t.tm_yday=-1; t.tm_wday=-1; t.tm_isdst=-1;
        locale_t loc=newlocale(LC_ALL_MASK,"C",NULL);
        if (!loc) return 0;
        char *end=use_locale ? call_parse_l(text,fmt,&t,loc) : strptime(text,fmt,&t);
        int valid=(used<0 ? !end : end==text+used) && t.tm_year==year && t.tm_mon==mon &&
            t.tm_mday==day && t.tm_hour==hour && t.tm_min==minute && t.tm_sec==second &&
            t.tm_wday==wday && t.tm_yday==yday && t.tm_isdst==dst && t.tm_gmtoff==offset &&
            (zone ? t.tm_zone && !strcmp(t.tm_zone,zone) : !t.tm_zone);
        freelocale(loc);
        return valid;
    }'''


def vectors():
    leap = dict(year=124, mon=1, day=29, wday=4, yday=59)
    yield '2024-02-29!', '%F', 10, leap
    yield '2024 060', '%Y %j', 8, leap
    yield '02/29/24!', '%D', 8, leap
    yield 'Feb 29 2024', '%B %e %Y', 11, leap
    yield '2024-02-29 23:59:59 +0545', '%F %T %z', 25, dict(leap, hour=23, minute=59, second=59, dst=0, offset=20700)
    yield 'Fri 2024-02-29', '%a %F', 14, dict(leap, wday=5)
    yield '2023-02-29', '%Y-%m-%d', 10, dict(leap, year=123, wday=3)
    yield '2023 366', '%Y %j', 8, dict(year=123, mon=12, day=1, wday=1, yday=365)
    yield '03/10/24!', '%x', 8, dict(year=124, mon=2, day=10, wday=0, yday=69)
    yield 'Sun Mar  3 04:05:06 2024!', '%c', 24, dict(year=124, mon=2, day=3, hour=4, minute=5, second=6, wday=0, yday=62)
    yield 'TueSDAY!', '%a', 7, dict(wday=2)
    yield 'Thurs', '%A', 3, dict(wday=4)
    yield 'jUn', '%h', 3, dict(mon=5)
    yield 'SeptemBER!', '%b', 9, dict(mon=8)
    yield ' 8', '%e', 2, dict(day=8)
    yield '68', '%y', 2, dict(year=168)
    yield '69', '%y', 2, dict(year=69)
    yield '18 98', '%C %y', 5, dict(year=-2)
    yield '70 20', '%y %C', 5, dict(year=170)
    yield '12345', '%Y', 4, dict(year=-666)
    yield '23:59:60', '%X', 8, dict(hour=23, minute=59, second=60)
    yield '23:59:61', '%T', -1, dict(hour=23, minute=59)
    yield '12:00:00 am', '%r', 11, {}
    yield '11:44 PM', '%I:%M %p', 8, dict(hour=23, minute=44)
    yield '7 pm', '%l %p', 4, dict(hour=19)
    yield '14pm', '%H%p', -1, dict(hour=14)
    yield '07:10', '%R', 5, dict(hour=7, minute=10)
    yield '2024-W01-3', '%G-W%V-%u', 10, dict(wday=3)
    yield '2024 07 2', '%Y %U %w', 9, dict(year=124, wday=2)
    yield '53', '%W', 2, {}
    yield '7', '%u', 1, dict(wday=0)
    yield '365', '%j', 3, dict(yday=364)
    yield '95', '%m', 1, dict(mon=8)
    yield '65', '%M', 1, dict(minute=6)
    yield '2024', '%EY', 4, dict(year=124)
    yield '02', '%Om', 2, dict(mon=1)
    yield ' \t%!', '%n%%%t', 3, {}
    yield '', '', 0, {}
    yield '+05:45!', '%z', 6, dict(dst=0, offset=20700)
    yield '-0330!', '%z', 5, dict(dst=0, offset=-12600)
    yield '+24', '%z', 3, dict(dst=0, offset=86400)
    yield 'Z', '%z', 1, dict(dst=0, zone='UTC')
    yield 'PDT', '%z', 3, dict(dst=1, offset=-25200, zone='PDT')
    yield 'GMT', '%Z', 3, dict(dst=0, zone='GMT')
    yield 'UTC', '%Z', 3, dict(dst=0, zone='UTC')
    yield '951782400', '%s', 9, dict(year=100, mon=1, day=29, wday=2, yday=59, dst=0, zone='UTC')
    for text, fmt in [('19', '%m'), ('32', '%d'), ('24', '%H'), (' 8', '%d'), ('00', '%I'),
                      ('000', '%j'), ('0', '%u'), ('54', '%W'), ('Fri', '%Ea'), ('24', '%OY'),
                      ('x', '%q'), ('x', '%'), ('+123', '%z'), ('-1', '%s'), ('abc', 'abd')]:
        yield text, fmt, -1, {}


def checks():
    defaults = dict(year=0, mon=0, day=0, hour=0, minute=0, second=0, wday=-1, yday=-1, dst=-1, offset=0)
    for use_locale, name in enumerate(('strptime', 'strptime_l')):
        for text, fmt, used, fields in vectors():
            values = [use_locale, json.dumps(text), json.dumps(fmt), used]
            values.extend(fields.get(key, default) for key, default in defaults.items())
            values.append(json.dumps(fields['zone']) if 'zone' in fields else 'NULL')
            yield name, f'{fmt!r} on {text!r}', 'ok=parse_time(' + ','.join(map(str, values)) + ');'
