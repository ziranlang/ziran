"""Compare live allocation sizes, heap movement, XML counts and page release."""


def declarations():
    yield '#include <malloc.h>'
    yield '#include <stdint.h>'
    yield '#include <sys/mman.h>'
    yield '#include <unistd.h>'
    yield r'''
    static int matches_count(const char *xml, int size, int count) {
        char prefix[64], entry[80];
        snprintf(prefix, sizeof prefix, "<alloc size=\"%d\" ", size);
        const char *row = strstr(xml, prefix);
        if (!count) return !row;
        snprintf(entry, sizeof entry, "%scount=\"%d\"/>\n", prefix, count);
        return row && !strncmp(row, entry, strlen(entry)) && !strstr(row + 1, prefix);
    }
    static int snapshot(int small, int large) {
        char *xml = NULL;
        size_t length = 0;
        FILE *stream = open_memstream(&xml, &length);
        if (!stream || malloc_info(0, stream) || fclose(stream)) abort();
        const char *start = "<malloc version=\"scudo-1\">\n", *end = "</malloc>\n";
        int ok = xml && strlen(xml) == length && length >= strlen(start) + strlen(end) &&
                 !strncmp(xml, start, strlen(start)) && !strcmp(xml + length - strlen(end), end) &&
                 matches_count(xml, 257, small) && matches_count(xml, 509, large);
        free(xml);
        return ok;
    }
    /* Save numeric page addresses while the allocations are live. After free,
       only the kernel queries mapping residency. No freed storage is read. */
    static int resident_pages(uintptr_t *addresses, int n, size_t page) {
        int present = 0;
        for (int i = 0; i < n; ++i) {
            unsigned char bit = 0;
            if (mincore((void *)addresses[i], page, &bit)) {
                if (errno != ENOMEM) abort();
            } else present += bit & 1;
        }
        return present;
    }
    static int purge_pages(void) {
        size_t page = getpagesize();
        unsigned char *blocks[128];
        uintptr_t addresses[128];
        if (!mallopt(M_DECAY_TIME, -1)) return 0;
        for (int i = 0; i < 128; ++i) {
            blocks[i] = malloc(4 * page);
            if (!blocks[i]) abort();
            memset(blocks[i], i, 4 * page);
            addresses[i] = (uintptr_t)blocks[i] / page * page + page;
        }
        int live = resident_pages(addresses, 128, page);
        for (int i = 0; i < 120; ++i) free(blocks[i]);
        int before = resident_pages(addresses, 120, page);
        int purged = mallopt(M_PURGE_ALL, 0);
        int after = resident_pages(addresses, 120, page);
        int ok = live == 128 && before == 120 && purged == 1 && after < before &&
                 resident_pages(addresses + 120, 8, page) == 8;
        for (int i = 120; i < 128; ++i) {
            if (blocks[i][0] != i || blocks[i][4 * page - 1] != i) ok = 0;
            free(blocks[i]);
        }
        return mallopt(M_DECAY_TIME, 1) == 1 && ok;
    }'''


def checks():
    yield 'malloc_usable_size', 'null pointer', 'ok = malloc_usable_size(NULL) == 0;'
    for expr, size in [('malloc(0)', 0), ('malloc(1)', 1), ('malloc(129)', 129),
                       ('calloc(13, 19)', 247), ('memalign(64, 261)', 261),
                       ('malloc(1048577)', 1048577)]:
        yield 'malloc_usable_size', expr, f'''
            void *p = {expr};
            ok = p && malloc_usable_size(p) == {size};
            free(p);'''
    for size in (13, 83, 16385):
        yield 'malloc_usable_size', f'resize from 79 to {size} bytes', f'''
            unsigned char *p = malloc(79);
            if (!p) abort();
            memset(p, 39, 79);
            p = realloc(p, {size});
            ok = p && malloc_usable_size(p) == {size} && p[0] == 39 && p[{min(79, size) - 1}] == 39;
            free(p);'''
    yield 'mallinfo', 'large mapping increases live and mapped bytes then releases both', '''
        size_t n = 1048577;
        struct mallinfo base = mallinfo();
        unsigned char *p = malloc(n);
        if (!p) abort();
        struct mallinfo live = mallinfo();
        free(p);
        struct mallinfo done = mallinfo();
        ok = live.uordblks >= base.uordblks + n && live.hblkhd >= base.hblkhd + n &&
             live.uordblks >= done.uordblks + n && live.hblkhd >= done.hblkhd + n;'''
    yield 'mallinfo', 'reallocation growth and shrink reflected in live bytes', '''
        size_t n = 1048576;
        void *p = malloc(n);
        if (!p) abort();
        struct mallinfo initial = mallinfo();
        p = realloc(p, 3 * n);
        if (!p) abort();
        struct mallinfo grown = mallinfo();
        p = realloc(p, 63);
        if (!p) abort();
        struct mallinfo shrunk = mallinfo();
        ok = grown.uordblks >= initial.uordblks + n && grown.uordblks >= shrunk.uordblks + 2 * n;
        free(p);'''
    yield 'malloc_info', 'same-size allocations counted independently through release', '''
        void *a = malloc(257), *b = calloc(1, 257);
        if (!a || !b) abort();
        ok = snapshot(2, 0);
        free(a);
        ok = ok && snapshot(1, 0);
        free(b);
        ok = ok && snapshot(0, 0);'''
    yield 'malloc_info', 'aligned and resized allocations move between XML size groups', '''
        void *a = memalign(64, 509), *b = malloc(257);
        if (!a || !b) abort();
        ok = snapshot(1, 1);
        b = realloc(b, 509);
        if (!b) abort();
        ok = ok && snapshot(0, 2);
        free(a);
        free(b);
        ok = ok && snapshot(0, 0);'''
    yield 'mallopt', 'unknown option rejected', 'ok = mallopt(1234567, 999) == 0;'
    yield 'mallopt', 'disable decay then purge freed pages and preserve live blocks', 'ok = purge_pages();'
