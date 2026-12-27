"""Bionic warning, error, resolver and signal output, including stream state."""

import json


def declarations():
    for name in ('err.h', 'error.h', 'netdb.h', 'signal.h', 'stdarg.h'):
        yield f'#include <{name}>'
    yield r'''static void prefix(void) { fputs("custom:",stderr); }
static void forwarded(int show_error,const char *fmt,...) {
    va_list args;
    va_start(args,fmt);
    if(show_error) vwarn(fmt,args); else vwarnx(fmt,args);
    va_end(args);
}
static int output(const char *expected) {
    char buf[384];
    if(fflush(stderr)) return 0;
    rewind(stderr);
    size_t size=fread(buf,1,sizeof buf,stderr);
    return size==strlen(expected) && !memcmp(buf,expected,size) && feof(stderr) && !ferror(stderr);
}'''


def compare(call, expected, condition='1'):
    return f'''if(freopen("diagnostic","w+b",stderr)!=stderr || remove("diagnostic"))return 21;
        setprogname("/bin/probe");errno=0;
        {call}
        ok=({condition}) && output({json.dumps(expected)});'''


def checks():
    for name, show_error, forward in [('warn', True, False), ('warnx', False, False),
                                      ('vwarn', True, True), ('vwarnx', False, True)]:
        for label, code, args, body, reason in [
                ('zero errno', '0', '"value=%04d",7', 'value=0007', 'Success'),
                ('string and hex', 'ENOENT', '"%s:%x","file",42u', 'file:2a', 'No such file or directory'),
                ('null format', 'EINVAL', 'NULL', None, 'Invalid argument'),
                ('empty format', 'EACCES', '""', '', 'Permission denied')]:
            call = f'forwarded({int(show_error)},{args})' if forward else f'{name}({args})'
            text = 'probe: ' + (body or '')
            if show_error:
                text += (': ' if body is not None else '') + reason
            yield name, label, compare(f'errno={code};{call};', text+'\n', f'errno=={code}')
    yield 'error', 'explicit errno replaces ambient errno', compare(
        'errno=EIO;error(0,ENOENT,"open %s","path");', 'probe: open path: No such file or directory\n')
    yield 'error', 'zero code omits suffix', compare(
        'errno=EINVAL;error(0,0,"n=%d",-7);', 'probe: n=-7\n')
    for line, shown in [(0, '0'), (37, '37'), (4000000000, '-294967296')]:
        yield 'error_at_line', f'file location {line}', compare(
            f'error_at_line(0,EBADF,"file.c",{line}u,"item %d",3);',
            f'probe:file.c:{shown}: item 3: Bad file descriptor\n')
    yield 'error_print_progname', 'custom prefix and restoration', compare('''
        error_print_progname=prefix;error(0,0,"one");error_at_line(0,0,"f",9,"two");
        error_print_progname=NULL;error(0,0,"three");''',
        'custom: one\ncustom:f:9: two\nprobe: three\n', 'error_print_progname==NULL')
    yield 'error_message_count', 'count both reporting functions', compare('''
        unsigned before=error_message_count;error(0,0,"first");error_at_line(0,0,"s",3,"second");''',
        'probe: first\nprobe:s:3: second\n', 'error_message_count==before+2')
    yield 'error_one_per_line', 'same location across distinct pointers and ordinary errors', compare('''
        char other[]="a.c";unsigned before=error_message_count;error_one_per_line=1;
        error_at_line(0,0,"a.c",2,"one");error(0,0,"plain");error_at_line(0,EINVAL,other,2,"skip");
        error_at_line(0,0,"a.c",3,"next");error_at_line(0,0,"a.c",2,"return");error_one_per_line=0;''',
        'probe:a.c:2: one\nprobe: plain\nprobe:a.c:3: next\nprobe:a.c:2: return\n',
        'error_message_count==before+4')
    yield 'error_one_per_line', 'disabled reports preserve the last filtered location', compare('''
        error_one_per_line=1;error_at_line(0,0,"c",4,"A");error_one_per_line=0;
        error_at_line(0,0,"d",9,"B");error_at_line(0,0,"d",9,"C");
        error_one_per_line=1;error_at_line(0,0,"c",4,"skip");error_one_per_line=0;''',
        'probe:c:4: A\nprobe:d:9: B\nprobe:d:9: C\n')
    for code, text in [(-1,'Resolver internal error'),(0,'Resolver Error 0 (no error)'),
                       (1,'Unknown host'),(2,'Host name lookup failure'),(3,'Unknown server error'),
                       (4,'No address associated with name'),(5,'Unknown resolver error')]:
        prefix = 'host' if code % 2 else ''
        yield 'herror', f'resolver error {code}', compare(
            f'h_errno={code};herror("{prefix}");', ('host: ' if prefix else '')+text+'\n')
    for name in ['psignal', 'psiginfo']:
        for number, desc, prefix in [('SIGINT','Interrupt','"signal"'), ('SIGSEGV','Segmentation fault','NULL'),
                                     ('SIGTERM','Terminated','""'), ('SIGSYS','Unknown signal 31','"signal"'),
                                     ('-1','Unknown signal -1','NULL'), ('65','Unknown signal 65','""')]:
            call = f'psignal({number},{prefix});'
            if name == 'psiginfo':
                call = f'''siginfo_t info={{0}};info.si_signo={number};info.si_code=SI_TKILL;
                           info.si_errno=EINVAL;info.si_pid=123;info.si_uid=456;psiginfo(&info,{prefix});'''
            yield name, number, compare(call, ('signal: ' if prefix=='"signal"' else '')+desc+'\n')
