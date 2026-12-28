"""Page-aligned allocation and rounded sizes in the LP32 Bionic ABI."""


def declarations():
    yield '#include <malloc.h>'
    yield '#include <stdint.h>'
    yield '#include <unistd.h>'
    # r28c exports these LP32 symbols but no longer declares them in malloc.h.
    yield '''#ifdef __ANDROID__
    void *valloc(size_t);
    void *pvalloc(size_t);
    #endif'''


def checks():
    for name in ('valloc', 'pvalloc'):
        for request, rounded in [('0', 'page'), ('1', 'page'), ('page - 1', 'page'),
                                 ('page', 'page'), ('page + 1', '2 * page'),
                                 ('2 * page', '2 * page'), ('2 * page + 37', '3 * page')]:
            expected = rounded if name == 'pvalloc' else 'requested'
            yield name, 'alignment and usable bytes for ' + request, f'''
                size_t page = getpagesize(), requested = {request}, expected = {expected};
                unsigned char *p = {name}(requested);
                ok = p && page && !((uintptr_t)p % page) && malloc_usable_size(p) == expected;
                if (ok && expected) {{
                    p[0] = 57;
                    p[expected - 1] = 93;
                    ok = p[0] == (expected == 1 ? 93 : 57) && p[expected - 1] == 93;
                }}
                free(p);'''
        yield name, 'growth preserves the old requested range', f'''
            size_t page = getpagesize();
            unsigned char *p = {name}(page + 1);
            if (!p) abort();
            memset(p, 71, page + 1);
            unsigned char *grown = realloc(p, 3 * page + 1);
            ok = grown && malloc_usable_size(grown) == 3 * page + 1 &&
                 grown[0] == 71 && grown[page] == 71;
            free(grown ? grown : p);'''
        for request in ('SIZE_MAX', 'SIZE_MAX - page + 2'):
            yield name, 'overflow at ' + request, f'''
                size_t page = getpagesize();
                volatile size_t size = {request};
                errno = 0;
                void *p = {name}(size);
                ok = !p && errno == ENOMEM;
                free(p);'''
