"""C utility checks with visible caller-owned state."""

HEADERS = ['#include <signal.h>', '#include <stdint.h>', '#include <search.h>', '#include <arpa/inet.h>',
           '#include <unistd.h>', '#include <malloc.h>', '#include <errno.h>',
           '#undef htonl', '#undef ntohl', '#undef htons', '#undef ntohs']
HELPERS = ['static int compare_key(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }',
           'struct link_node { struct link_node *next, *prev; int payload; };']


def checks():
    for name in ('htonl', 'ntohl', 'htons', 'ntohs'):
        values = [('0', '0'), ('0x80ff', '0xff80'), ('0x1234', '0x3412')] if name.endswith('s') else [
            ('0', '0'), ('0x80ff0001U', '0x0100ff80U'), ('0x12345678U', '0x78563412U')]
        for x, y in values:
            yield name, x, f'ok = {name}({x}) == {y};'
    for count, expected in [(0, 'ZZZZZZ'), (4, 'badcZZ'), (5, 'badcZZ')]:
        yield 'swab', f'abcde, {count} bytes', (f'char buf[7] = "ZZZZZZ"; swab("abcde", buf, {count}); '
                                             f'ok = !memcmp(buf, "{expected}", 7);')
    yield 'lfind', 'first match, missing key, empty array', '''
        int data[4] = {8,4,8,3}; int key = 8; size_t size = 4;
        ok = lfind(&key, data, &size, sizeof(int), compare_key) == data && size == 4;
        key = 6; ok = ok && !lfind(&key, data, &size, sizeof(int), compare_key) && size == 4;
        size = 0; key = 8; ok = ok && !lfind(&key, data, &size, sizeof(int), compare_key);'''
    yield 'lsearch', 'insert missing, keep present element', '''
        int data[4] = {8,4,99,77}; int key = 3; size_t size = 2;
        ok = lsearch(&key, data, &size, sizeof(int), compare_key) == data + 2 &&
             size == 3 && data[2] == 3 && data[3] == 77;
        key = 4; ok = ok && lsearch(&key, data, &size, sizeof(int), compare_key) == data + 1 && size == 3;'''
    for name in ('insque', 'remque'):
        yield name, 'linear list, insert and remove middle node', '''
            struct link_node a = {NULL,NULL,1}, b = {NULL,NULL,2}, c = {NULL,NULL,3};
            insque(&a, NULL); insque(&c, &a); insque(&b, &a);
            ok = !a.prev && a.next == &b && b.prev == &a && b.next == &c && c.prev == &b && !c.next;
            remque(&b); ok = ok && a.next == &c && c.prev == &a && a.payload == 1 && c.payload == 3;
            remque(&c); ok = ok && !a.next;'''
    yield 'reallocarray', 'grow, reject multiplication overflow, preserve allocation', '''
        int *a = reallocarray(NULL, 2, sizeof(int)); if (!a) return 40;
        a[0] = 13; a[1] = 17; int *b = reallocarray(a, 7, sizeof(int)); if (!b) return 41;
        b[6] = 37; volatile size_t count = (size_t)-1; errno = 0;
        void *failed = reallocarray(b, count, 2);
        ok = !failed && errno == ENOMEM && b[0] == 13 && b[1] == 17 && b[6] == 37;
        if (failed) free(failed); else free(b);'''
    yield 'rand_r', 'independent seeds and exact replay within each library', '''
        unsigned a = 7, b = 7, other = 31; int changed = 0; ok = 1;
        for (int i = 0; i < 16; i++) {
          int x = rand_r(&a), y = rand_r(&other), z = rand_r(&b);
          if (x != z || a != b || x < 0 || x > RAND_MAX) ok = 0;
          if (x != y) changed = 1;
        }
        ok = ok && changed && a != 7;'''
    for name in ('gmtime_r', 'localtime_r'):
        yield name, 'independent buffers, epoch and leap day in UTC', (
            'time_t zero = 0, leap = 951782400; struct tm a, b; '
            f'ok = {name}(&zero, &a) == &a && {name}(&leap, &b) == &b && '
            'a.tm_year == 70 && a.tm_mon == 0 && a.tm_mday == 1 && a.tm_wday == 4 && '
            'b.tm_year == 100 && b.tm_mon == 1 && b.tm_mday == 29 && b.tm_yday == 59;')
    for name in ('timegm', 'timelocal'):
        yield name, 'normalize February 30, 2000 in UTC', (
            'struct tm t = {0}; t.tm_year = 100; t.tm_mon = 1; t.tm_mday = 30; '
            f'ok = {name}(&t) == 951868800 && t.tm_mon == 2 && t.tm_mday == 1 && t.tm_wday == 3;')
    for name, arg in [('asctime_r', 'gmtime(&zero)'), ('ctime_r', '&zero')]:
        yield name, 'format epoch into caller buffer', (
            'char buf[27]; buf[26] = 33; time_t zero = 0; '
            f'ok = {name}({arg}, buf) == buf && !strcmp(buf, "Thu Jan  1 00:00:00 1970\\n") && buf[26] == 33;')
    for suffix in ('', '64'):
        prefix = f'sigset{suffix}_t s; int width = (int)sizeof(s) * 8; '
        empty, fill, add, delete, member = [f'sig{op}{suffix}' for op in
                                            ('emptyset', 'fillset', 'addset', 'delset', 'ismember')]
        for name, initial, expected in [(empty, fill, 0), (fill, empty, 1)]:
            yield name, 'replace inverse set, inspect every bit', prefix + f'''
                ok = !{initial}(&s) && !{name}(&s);
                for (int i = 1; i <= width; i++) if ({member}(&s,i) != {expected}) ok = 0;'''
        for name, initial, expected in [(add, empty, 1), (delete, fill, 0)]:
            yield name, 'change each even bit twice, preserve odd bits', prefix + f'''
                ok = !{initial}(&s);
                for (int i = 2; i <= width; i += 2) if ({name}(&s,i) || {name}(&s,i)) ok = 0;
                for (int i = 1; i <= width; i++) if ({member}(&s,i) != ({expected} ^ (i & 1))) ok = 0;'''
        yield member, 'first and last members only', prefix + f'''
            ok = !{empty}(&s) && !{add}(&s,1) && !{add}(&s,width);
            for (int i = 1; i <= width; i++) if ({member}(&s,i) != (i == 1 || i == width)) ok = 0;'''
        for name in (add, delete, member):
            for invalid in ('-1', '0', 'width+1'):
                yield name, 'out of range ' + invalid, prefix + f'''
                    ok = !{empty}(&s) && !{add}(&s,width); errno = 0;
                    ok = ok && {name}(&s,{invalid}) == -1 && errno == EINVAL &&
                        {member}(&s,width) == 1 && !{member}(&s,1);'''
