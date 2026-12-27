"""Explicit POSIX timezone strings independent of installed zone databases."""


def declarations():
    yield '#include <time.h>'
    yield '''static int select_zone(const char *spec) {
        if (setenv("TZ", spec, 1)) return 0;
        tzset();
        return 1;
    }
    static int stamp(struct tm *t, const char *text, long offset, const char *zone) {
        char buf[48];
        return t && t->TM_ZONE && !strcmp(t->tm_zone, zone) && t->tm_gmtoff == offset &&
               !t->tm_isdst && strftime(buf, sizeof buf, "%F %T %j %w", t) == strlen(text) &&
               !strcmp(buf, text);
    }'''


def checks():
    for bad in ('ABC168', 'ABC4:60', 'ABC1:00:61', '<ABC', '12', 'Invalid/No_Such_Zone'):
        yield 'tzalloc', 'reject ' + bad, f'''
            errno=0; timezone_t z=tzalloc("{bad}"); ok=!z && errno==ENOENT; tzfree(z);'''
    yield 'tzalloc', 'own the supplied zone string', '''
        char buf[]="NPT-5:45"; timezone_t z=tzalloc(buf); strcpy(buf,"AAA1");
        time_t t=0; struct tm out;
        ok=z && stamp(localtime_rz(z,&t,&out),"1970-01-01 05:45:00 001 4",20700,"NPT");
        tzfree(z);'''
    yield 'tzfree', 'free one of two identical zones and a null handle', '''
        timezone_t a=tzalloc("NST3:30"), b=tzalloc("NST3:30");
        int separate=a && b && a!=b; tzfree(a); tzfree(NULL);
        time_t t=0; struct tm out;
        ok=separate && stamp(localtime_rz(b,&t,&out),"1969-12-31 20:30:00 365 3",-12600,"NST");
        tzfree(b);'''
    for spec, zone, offset, seconds, text in (
            ('UTC0', 'UTC', 0, -1, '1969-12-31 23:59:59 365 3'),
            ('NPT-5:45', 'NPT', 20700, 951782400, '2000-02-29 05:45:00 060 2'),
            ('NST3:30', 'NST', -12600, 951868800, '2000-02-29 20:30:00 060 2'),
            ('<+03>-3', '+03', 10800, -3600, '1970-01-01 02:00:00 001 4'),
            ('ABC0:00:30', 'ABC', -30, 0, '1969-12-31 23:59:30 365 3'),
            ('XXX167', 'XXX', -601200, 0, '1969-12-25 01:00:00 359 4'),
            ('', 'UTC', 0, -86400, '1969-12-31 00:00:00 365 3')):
        setup = f'timezone_t z=tzalloc("{spec}"); time_t t={seconds}; struct tm out; '
        expected = f'stamp(&out,"{text}",{offset},"{zone}")'
        label = f'{spec!r} at {seconds}'
        yield 'localtime_rz', label, setup + f'''
            ok=z && localtime_rz(z,&t,&out)==&out && t=={seconds} && {expected}; tzfree(z);'''
        yield 'mktime_z', label + ' normalized', setup + f'''
            if (z && localtime_rz(z,&t,&out)) {{
                out.tm_mday--; out.tm_hour+=24; out.tm_yday=-1; out.tm_wday=-1; out.tm_isdst=-1;
                ok=mktime_z(z,&out)=={seconds} && {expected};
            }}
            tzfree(z);'''
    yield 'mktime_z', 'reject forced DST in a fixed zone', '''
        timezone_t z=tzalloc("UTC0"); struct tm out={0}; out.tm_year=124; out.tm_mday=1; out.tm_isdst=1;
        ok=z && mktime_z(z,&out)==-1 && out.tm_isdst==1; tzfree(z);'''
    yield 'tzset', 'process conversion changes independently of a live handle', '''
        time_t t=0; struct tm out; timezone_t z=tzalloc("NPT-5:45");
        ok=z && select_zone("NST3:30") && stamp(localtime(&t),"1969-12-31 20:30:00 365 3",-12600,"NST") &&
           stamp(localtime_rz(z,&t,&out),"1970-01-01 05:45:00 001 4",20700,"NPT") &&
           select_zone("UTC0") && stamp(localtime_r(&t,&out),"1970-01-01 00:00:00 001 4",0,"UTC") &&
           stamp(localtime_rz(z,&t,&out),"1970-01-01 05:45:00 001 4",20700,"NPT"); tzfree(z);'''
    yield 'tzset', 'mktime uses the new process offset', '''
        struct tm t={0}; t.tm_year=70; t.tm_mday=1; t.tm_isdst=-1;
        ok=select_zone("NPT-5:45") && mktime(&t)==-20700 &&
           stamp(&t,"1970-01-01 00:00:00 001 4",20700,"NPT");'''
    for spec, standard, summer, west in (('NPT-5:45', 'NPT', '', -20700),
                                          ('EST5EDT,M3.2.0/2,M11.1.0/2', 'EST', 'EDT', 18000),
                                          ('<+03>-3', '+03', '', -10800),
                                          ('NST3:30', 'NST', '', 12600), ('UTC0', 'UTC', '', 0)):
        selected = f'ok=select_zone("{spec}") && '
        yield 'tzname', spec, selected + f'!strcmp(tzname[0],"{standard}") && !strcmp(tzname[1],"{summer}");'
        yield 'daylight', spec, selected + f'daylight=={int(bool(summer))};'
        yield 'timezone', spec, selected + f'timezone=={west};'
