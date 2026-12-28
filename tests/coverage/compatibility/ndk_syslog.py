"""Observe static Bionic's log records on a Linux host without Android logd."""

import json
import sys

import ndk_io

SUITES = (sys.modules[__name__],)
INPUTS = (ndk_io,)
LIBRARIES = {}


def declarations():
    yield r'''#include <stdarg.h>
#include <syslog.h>
#include <unistd.h>

static void forwarded(int priority, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsyslog(priority, fmt, args);
    va_end(args);
}

/* Capture descriptor 2 in an unlinked file. The longest two records
   exceed some pipe capacities, and embedded newlines are significant. */
static int begin_capture(void) {
    if (freopen("syslog-output", "w+b", stderr) != stderr || remove("syslog-output")) return 0;
    setprogname("/bin/probe");
    setlogmask(LOG_UPTO(LOG_DEBUG));
    return 1;
}

static int exact(const char *expected) {
    char data[2304];
    if (fflush(stderr) || fseek(stderr, 0, SEEK_SET)) return 0;
    size_t count = fread(data, 1, sizeof data, stderr);
    return feof(stderr) && !ferror(stderr) && count == strlen(expected) && !memcmp(data, expected, count);
}

static int boundary(int forward, int length) {
    char text[1537], expected[2100];
    for (int i = 0; i < length; i++) text[i] = 'a' + i % 26;
    text[length] = 0;
    openlog("edge", LOG_PERROR, LOG_USER);
    if (forward) forwarded(LOG_INFO, "%s", text);
    else syslog(LOG_INFO, "%s", text);
    int n = length > 1023 ? 1023 : length;
    int size = snprintf(expected, sizeof expected, "edge: %.*s\nedge: %.*s\n", n, text, n, text);
    return size == 2 * (n + 7) && exact(expected);
}'''


def capture(body, expected, condition='1'):
    return f'''if (!begin_capture()) return 22;
        {body}
        ok = ({condition}) && exact({json.dumps(expected)});'''


def checks():
    # In this environment the static logger writes one record to fd 2.
    # LOG_PERROR adds an independent copy, even for an empty message.
    yield 'openlog', 'borrowed tag follows mutation', capture('''
        char tag[] = "alpha";
        openlog(tag, 0, LOG_USER);
        syslog(LOG_INFO, "one");
        tag[0] = 'b';
        syslog(LOG_ERR, "two");
        closelog();''', 'alpha: one\nblpha: two\n')
    yield 'openlog', 'null tag uses current program basename', capture('''
        openlog(NULL, LOG_PERROR, LOG_DAEMON);
        setprogname("/new/renamed");
        syslog(LOG_WARNING, "message");''', 'renamed: message\n' * 2)
    yield 'openlog', 'empty tag differs from null', capture('''
        openlog("", 0, LOG_USER);
        syslog(LOG_NOTICE, "empty");''', ': empty\n')
    yield 'openlog', 'replace tag and clear stderr option', capture('''
        openlog("first", LOG_PERROR | LOG_PID, LOG_LOCAL2);
        syslog(LOG_INFO, "before");
        openlog("second", LOG_NDELAY | LOG_NOWAIT, LOG_USER);
        syslog(LOG_INFO, "after");''', 'first: before\n' * 2 + 'second: after\n')
    for count in (1, 2):
        yield 'closelog', f'close {count} times resets tag and options but retains mask', capture('''
            openlog("old", LOG_PERROR, LOG_USER);
            setlogmask(LOG_MASK(LOG_INFO));
            syslog(LOG_INFO, "before");
            ''' + 'closelog();' * count + '''
            syslog(LOG_WARNING, "hidden");
            syslog(LOG_INFO, "after");''', 'old: before\n' * 2 + 'probe: after\n',
            'setlogmask(0) == LOG_MASK(LOG_INFO)')
    for forward, (name, call) in enumerate((('syslog', 'syslog'), ('vsyslog', 'forwarded'))):
        priorities = ('EMERG', 'ALERT', 'CRIT', 'ERR', 'WARNING', 'NOTICE', 'INFO', 'DEBUG')
        for number, priority in enumerate(priorities):
            yield name, priority + ' mask with facility and suppressed neighbors', capture(f'''
                openlog("mask", LOG_PERROR, LOG_LOCAL0);
                setlogmask(LOG_MASK(LOG_{priority}));
                for (int i = 0; i <= LOG_DEBUG; i++) {call}(LOG_LOCAL7 | i, "priority %d", i);''',
                f'mask: priority {number}\n' * 2)
        for label, args, text in (
                ('format fields', '"%s %04d %#x %%", "item", 7, 42u', 'item 0007 0x2a %'),
                ('dynamic precision', '"%.*s", 3, "abcdef"', 'abc'),
                ('embedded null', '"a%cb", 0', 'a'),
                ('empty body', '"%s", ""', ''),
                ('multiline', '"one\\ntwo"', 'one\ntwo'),
                ('trailing newline', '"end\\n"', 'end\n'),
                ('two trailing newlines', '"end\\n\\n"', 'end\n\n'),
                ('saved errno', '"%m"', 'No such file or directory')):
            record = 'tag: ' + text
            yield name, label, capture(f'''
                openlog("tag", LOG_PERROR, LOG_DAEMON);
                errno = ENOENT;
                {call}(LOG_NOTICE, {args});''', record + '\n' + record + ('' if text.endswith('\n') else '\n'),
                'errno == ENOENT')
        for length in (1022, 1023, 1024, 1536):
            yield name, f'{length} bytes before formatting limit', (
                f'if (!begin_capture()) return 22; ok = boundary({forward}, {length});')


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)


if __name__ == '__main__':
    from ndk_children import observe
    from ndk_libc_reference import verify

    observe(lambda: verify(sys.modules[__name__]))
