"""Path parsing, keyed hash tables and caller-owned tree elements."""

HELPERS = [
    '#ifdef __ANDROID__',
    'extern char *__gnu_basename(const char *p);',
    '#endif',
    '#include <libgen.h>',
    'static int visit_count, visit_order, bad_visit, disposed;',
    '''static void observe(const void *node, VISIT kind, int depth) {
        int value = **(int *const *)node;
        if (depth < 0 || depth > 2 || (value == 4 && depth)) bad_visit = 1;
        if (kind == leaf || kind == postorder) visit_order = visit_order * 10 + value;
        visit_count++;
    }''',
    'static void dispose_key(void *key) { disposed += *(int *)key; }',
]


def checks():
    for path, base, directory in [('', '.', '.'), ('a', 'a', '.'), ('//', '/', '/'),
                                  ('/x', 'x', '/'), ('a/b', 'b', 'a'),
                                  ('/usr//local///bin///', 'bin', '/usr//local')]:
        for name, expected in [('basename', base), ('dirname', directory),
                               ('__gnu_basename', path.rsplit('/', 1)[-1])]:
            yield name, repr(path), (f'char path[] = "{path}"; char *p = {name}(path); '
                                     f'ok = p && !strcmp(p,"{expected}") && !strcmp(path,"{path}");')
    for name in ('hcreate', 'hsearch', 'hdestroy'):
        yield name, 'insert, find equal key, destroy and recreate empty', '''
            int a = 5, b = 8; char copy[] = "key";
            ENTRY first = {"key",&a}, second = {copy,&b};
            if (!hcreate(4)) return 58;
            ENTRY *p = hsearch(first,ENTER);
            ok = p && p->data == &a && hsearch(second,FIND) == p && hsearch(second,ENTER) == p && p->data == &a;
            hdestroy(); if (!hcreate(4)) return 59;
            errno = 0; ok = ok && !hsearch(first,FIND) && errno == ESRCH && a == 5;
            hdestroy();'''
    for name in ('hcreate_r', 'hsearch_r', 'hdestroy_r'):
        yield name, 'separate tables, independent lifetimes and same key', '''
            struct hsearch_data left = {0}, right = {0}; int a = 5, b = 8;
            ENTRY first = {"key",&a}, other = {"key",&b}, *p = NULL, *q = NULL;
            if (!hcreate_r(3,&left) || !hcreate_r(3,&right)) return 60;
            ok = hsearch_r(first,ENTER,&p,&left) && p && p->data == &a;
            errno = 0; ok = ok && !hsearch_r(first,FIND,&q,&right) && errno == ESRCH;
            ok = ok && hsearch_r(other,ENTER,&q,&right) && q && q->data == &b && p->data == &a;
            hdestroy_r(&left);
            ok = ok && hsearch_r(first,FIND,&p,&right) && p == q && p->data == &b;
            hdestroy_r(&right);'''
    setup = '''
        void *root = NULL; int keys[] = {4,2,6,1,3,5,7}, key = 2, missing = 9;
        for (int i = 0; i < 7; i++) if (!tsearch(keys+i,&root,compare_key)) return 61;
        disposed = 0;'''
    yield 'tsearch', 'equal key keeps original pointer', setup + '''
        void *slot = tsearch(&key,&root,compare_key);
        ok = slot && *(int **)slot == keys+1; tdestroy(root,dispose_key);'''
    yield 'tfind', 'present and absent key', setup + '''
        void *slot = tfind(&key,&root,compare_key);
        ok = slot && *(int **)slot == keys+1 && !tfind(&missing,&root,compare_key); tdestroy(root,dispose_key);'''
    yield 'twalk', 'visit order, depths and leaf count', setup + '''
        visit_count = 0; visit_order = 0; bad_visit = 0; twalk(root,observe);
        ok = !bad_visit && visit_count == 13 && visit_order == 1234567; tdestroy(root,dispose_key);'''
    yield 'tdelete', 'remove two-child node and root, retain successor', setup + '''
        ok = !tdelete(&missing,&root,compare_key) && tdelete(&key,&root,compare_key) &&
             !tfind(&key,&root,compare_key) && tfind(keys+4,&root,compare_key);
        tdelete(keys,&root,compare_key);
        ok = ok && !tfind(keys,&root,compare_key) && tfind(keys+5,&root,compare_key);
        tdestroy(root,dispose_key); ok = ok && disposed == 22;'''
    yield 'tdestroy', 'dispose all seven keys once', setup + '''
        tdestroy(root,dispose_key); ok = disposed == 28;'''
