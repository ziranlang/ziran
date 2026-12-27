"""Android pathname matching and expansion over a private directory tree."""

import json


def declarations():
    yield '#include <fnmatch.h>'
    yield '#include <glob.h>'
    yield '''static int make_glob_tree(void) {
        return create_tree() && put_file("tree/.dot") && put_file("tree/sub/abc");
    }
    static int clean_glob_tree(void) {
        return !unlink("tree/sub/abc") && !unlink("tree/.dot") && remove_tree();
    }
    static int glob_errors;
    static int stop_glob(const char *path,int code) {
        ++glob_errors;
        return 1;
    }'''


def matches():
    yield '', '', '0', True
    yield '*', '', '0', True
    yield '?', '', '0', False
    yield 'a**b*c?', 'abbccc1', '0', True
    yield 'a*b*c?', 'abc', '0', False
    yield 'a?b', 'a/b', '0', True
    yield '[a-c]x[!1-4]', 'ax0', '0', True
    yield '[a-c]x[!1-4]', 'bx3', '0', False
    yield '[^A-C]', 'B', '0', False
    yield '[]-]', ']', '0', True
    yield '[]-]', '-', '0', True
    yield 'x[', 'x[', '0', True
    yield r'a\*b', 'a*b', '0', True
    yield r'a\*b', 'axxb', '0', False
    yield r'a\*b', r'a\xxb', 'FNM_NOESCAPE', True
    yield 'a*', 'Axx', '0', False
    yield '[a-c]X', 'Bx', 'FNM_CASEFOLD', True
    yield 'A??', 'abc', 'FNM_IGNORECASE', True
    yield 'src', 'src/a/b', 'FNM_LEADING_DIR', True
    yield 'src', 'srcx/a', 'FNM_LEADING_DIR', False
    yield '*.c', 'a/b.c', '0', True
    yield '[.]x', '.x', 'FNM_PERIOD', False
    yield '.*', '.x', 'FNM_PERIOD', True
    yield '*', '.x', 'FNM_PERIOD', False
    yield 'a/*', 'a/.x', 'FNM_PERIOD', True
    for token in ('*', '?', '[/]'):
        yield 'a' + token + 'b', 'a/b', 'FNM_PATHNAME', False
    for pat, text in [('a/*', 'a/.x'), ('*/?', 'a/.'), ('a/*/c', 'a/.b/c')]:
        yield pat, text, 'FNM_PATHNAME|FNM_PERIOD', False
    yield 'a/*', 'a/b/c', 'FNM_FILE_NAME|FNM_LEADING_DIR', True
    yield '*.c/*.*', 'a.c/b.c', 'FNM_PATHNAME', True
    yield '', '/', 'FNM_LEADING_DIR', False
    yield '*', '/', 'FNM_PATHNAME|FNM_LEADING_DIR', True
    yield '*a', 'a/b', 'FNM_LEADING_DIR', False
    yield '*a', 'a/b', 'FNM_PATHNAME|FNM_LEADING_DIR', True
    yield 'a[!/]', 'ab', 'FNM_PATHNAME', False
    yield r'[\/a]', 'a', 'FNM_PATHNAME', False
    yield '[[:unknown:]]', '[]', '0', True
    yield '[[:alpha:]0]', '0', '0', True
    yield '[![:digit:]]', '8', '0', False
    yield '[[:lower:]]', 'A', 'FNM_CASEFOLD', False
    yield '[[:upper:]]', 'A', 'FNM_CASEFOLD', False
    yield '[[:upper:]]', 'a', 'FNM_CASEFOLD', True
    for kind, value in [('alpha', 'Z'), ('alnum', '0'), ('blank', '\t'), ('cntrl', '\r'),
                        ('digit', '4'), ('graph', '@'), ('lower', 'a'), ('print', ' '),
                        ('punct', '!'), ('space', '\n'), ('upper', 'Y'), ('xdigit', 'b')]:
        yield f'[[:{kind}:]]', value, '0', True


def checks():
    for pattern, text, flags, matches_text in matches():
        code = '0' if matches_text else 'FNM_NOMATCH'
        yield 'fnmatch', f'{pattern!r} vs {text!r}, {flags}', (
            f'ok=fnmatch({json.dumps(pattern)},{json.dumps(text)},{flags})=={code};')
    start = 'if (!make_glob_tree()) return 91; glob_t g={0};\n'
    finish = '\n globfree(&g); if (!clean_glob_tree()) return 92;'
    for pattern, flags, names in [
            ('tree/*', '0', ['alpha', 'ref', 'sub', 'zulu']),
            ('tree/*', 'GLOB_MARK', ['alpha', 'ref', 'sub/', 'zulu']),
            ('tree/*/???', '0', ['sub/abc']),
            ('tree/[as]*', '0', ['alpha', 'sub']),
            ('tree/.d*', '0', ['.dot']),
            ('tree/ref', '0', ['ref']),
            ('tree/{z*,a*}', 'GLOB_BRACE', ['alpha', 'zulu']),
            ('tree/x*', 'GLOB_NOCHECK', ['x*']),
            ('tree/missing', 'GLOB_NOMAGIC', ['missing'])]:
        count = len(names)
        paths = ''.join(f' && !strcmp(g.gl_pathv[{i}],"tree/{name}")' for i, name in enumerate(names))
        yield 'glob', f'{pattern}, {flags}', start + f'''
            ok=!glob("{pattern}",{flags},NULL,&g) && g.gl_pathc=={count} &&
               g.gl_pathv && !g.gl_pathv[{count}]{paths};''' + finish
    yield 'glob', 'append with two reserved slots', start + '''
        g.gl_offs=2;
        ok=!glob("tree/z*",GLOB_DOOFFS,NULL,&g) &&
           !glob("tree/a*",GLOB_DOOFFS|GLOB_APPEND,NULL,&g) &&
           g.gl_pathc==2 && g.gl_matchc==1 && (g.gl_flags&GLOB_MAGCHAR) &&
           !g.gl_pathv[0] && !g.gl_pathv[1] && !strcmp(g.gl_pathv[2],"tree/zulu") &&
           !strcmp(g.gl_pathv[3],"tree/alpha") && !g.gl_pathv[4];''' + finish
    yield 'glob', 'no matches', start + '''
        ok=glob("tree/none*",0,NULL,&g)==GLOB_NOMATCH && !g.gl_pathc;''' + finish
    yield 'glob', 'absent parent directory skips callback', start + '''
        glob_errors=0;
        ok=glob("tree/none/*",0,stop_glob,&g)==GLOB_NOMATCH && !glob_errors;''' + finish
    yield 'globfree', 'release and reuse vector', start + '''
        if (glob("tree/*",0,NULL,&g) || g.gl_pathc!=4) return 93;
        globfree(&g);
        ok=!glob("tree/sub/*",0,NULL,&g) && g.gl_pathc==2 &&
           !strcmp(g.gl_pathv[0],"tree/sub/abc") && !strcmp(g.gl_pathv[1],"tree/sub/hidden");''' + finish
