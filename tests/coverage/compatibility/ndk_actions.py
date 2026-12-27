"""Check file action lists without launching a child, plus Android message catalogs."""


def declarations():
    return ['#include <spawn.h>', '#include <fcntl.h>', '#include <limits.h>', '#include <nl_types.h>']


def checks():
    prefix = 'posix_spawn_file_actions_'
    start = '''posix_spawn_file_actions_t a = NULL;
        if (posix_spawn_file_actions_init(&a) || !a) return 2;'''
    finish = '''if (posix_spawn_file_actions_destroy(&a) || a) return 3;'''
    yield prefix + 'init', 'two independent lists', start + '''
        posix_spawn_file_actions_t b = NULL;
        if (posix_spawn_file_actions_init(&b)) return 2;
        ok = b && b != a && !posix_spawn_file_actions_addclose(&b, 2);
        if (posix_spawn_file_actions_destroy(&b) || b) return 3;
        ok = ok && !posix_spawn_file_actions_addclose(&a, 1);
        ''' + finish
    for count in (0, 1, 40):
        yield prefix + 'destroy', f'release {count} actions and reinitialize', start + f'''
            for (int i=0; i<{count}; ++i) {{
                if (posix_spawn_file_actions_addopen(&a, i, "file", O_RDONLY, 0)) return 4;
            }}
            ok = !posix_spawn_file_actions_destroy(&a) && !a;
            if (posix_spawn_file_actions_init(&a) || !a) return 5;
            ''' + finish
    for op, arguments in [('addopen', 'FD, "out", O_CREAT | O_WRONLY | O_TRUNC, 0640'),
                          ('addclose', 'FD'), ('adddup2', '1, FD'), ('adddup2', 'FD, 2'),
                          ('addfchdir_np', 'FD')]:
        name = prefix + op
        for fd in ('INT_MIN', '-1', '0', '1', '27', 'INT_MAX'):
            args = arguments.replace('FD', fd)
            status = 'EBADF' if fd in ('INT_MIN', '-1') else '0'
            yield name, args, start + f'''
                ok = {name}(&a, {args}) == {status};
                ok = ok && !posix_spawn_file_actions_addclose(&a, 0);
                ''' + finish
    for path in ('', '.', '..', '/missing/path'):
        yield prefix + 'addchdir_np', f'defer "{path}"', start + f'''
            char path[] = "{path}";
            ok = !posix_spawn_file_actions_addchdir_np(&a, path);
            path[0] = 'x';
            ok = ok && !posix_spawn_file_actions_addchdir_np(&a, ".");
            ''' + finish
    for catalog, flag in [('', '0'), ('ziran', 'NL_CAT_LOCALE'), ('/missing/file', '0')]:
        yield 'catopen', f'"{catalog}", {flag}', f'ok = catopen("{catalog}", {flag}) == (nl_catd)-1L;'
    for key, message in [(0, ''), (1, 'file'), (-1, 'error')]:
        yield 'catgets', f'message {key}', f'''
            nl_catd c = catopen("ziran", NL_CAT_LOCALE);
            char msg[] = "{message}";
            ok = catgets(c, NL_SETD, {key}, msg) == msg;'''
    yield 'catclose', 'unavailable catalog', '''
        nl_catd c = catopen("ziran", 0);
        errno = 0;
        ok = catclose(c) == -1 && errno == EBADF;'''
