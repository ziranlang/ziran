"""Exact sizes of live Bionic allocations, including aligned and resized storage."""


def declarations():
    yield '#include <malloc.h>'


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
    for expr, size in [('aligned_alloc(64, 192)', 192), ('realloc(NULL, 11)', 11),
                       ('reallocarray(NULL, 5, 29)', 145), ('strdup("abcd")', 5)]:
        yield 'malloc_usable_size', expr, f'''
            void *p = {expr};
            ok = p && malloc_usable_size(p) == {size};
            free(p);'''
    yield 'malloc_usable_size', 'independent allocations in the same size class', '''
        void *a = malloc(67), *b = malloc(70);
        if (!a || !b) abort();
        ok = malloc_usable_size(a) == 67 && malloc_usable_size(b) == 70;
        free(a);
        a = malloc(74);
        ok = ok && a && malloc_usable_size(a) == 74 && malloc_usable_size(b) == 70;
        free(a); free(b);'''
    yield 'malloc_usable_size', 'aligned allocation survives resize and overflow', '''
        void *block = NULL;
        if (posix_memalign(&block, 128, 83) || !block) abort();
        ok = malloc_usable_size(block) == 83;
        memset(block, 55, 83);
        unsigned char *p = reallocarray(block, 11, 13);
        if (!p) abort();
        ok = ok && malloc_usable_size(p) == 143 && p[0] == 55 && p[82] == 55;
        volatile size_t excessive = (size_t)-1;
        errno = 0;
        ok = ok && !reallocarray(p, excessive, 3) && errno == ENOMEM &&
             malloc_usable_size(p) == 143 && p[0] == 55 && p[82] == 55;
        free(p);'''
