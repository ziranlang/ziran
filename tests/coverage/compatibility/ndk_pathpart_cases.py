"""Check exact writes, required sizes, errno and unchanged input bytes."""

import json


def declarations():
    yield '#include <libgen.h>'
    yield '''static int part(int directory, const char *input, const char *expected, int query, size_t n) {
        char source[128], bytes[128];
        size_t length=strlen(expected);
        memset(bytes,35,sizeof bytes);
        if (input) strcpy(source,input);
        char *path=input ? source : NULL, *buf=query ? NULL : bytes+1;
        errno=0;
        int result=directory ? dirname_r(path,buf,n) : basename_r(path,buf,n);
        int error=errno;
        if (input && strcmp(input,source)) return 0;
        if (!query && n<=length) {
            if (result!=-1 || error!=ERANGE) return 0;
        } else if (result!=(int)length || error) return 0;
        size_t written=0;
        if (!query && n) {
            written=length<n ? length : n-1;
            if (memcmp(bytes+1,expected,written) || bytes[1+written]) return 0;
            written++;
        }
        if (bytes[0]!=35) return 0;
        for (size_t i=written+1;i<sizeof bytes;i++) if (bytes[i]!=35) return 0;
        return 1;
    }'''


def checks():
    for path, base, parent in ((None, '.', '.'), ('', '.', '.'), ('/', '/', '/'), ('////', '/', '/'),
                               ('alpha', 'alpha', '.'), ('///root', 'root', '/'), ('x///y/', 'y', 'x'),
                               ('//alpha/beta///', 'beta', '//alpha'), ('./a/../', '..', './a'),
                               ('/usr//local///bin///', 'bin', '/usr//local'), ('dir/.hidden', '.hidden', 'dir')):
        arg = 'NULL' if path is None else json.dumps(path)
        for directory, name, expected in ((0, 'basename_r', base), (1, 'dirname_r', parent)):
            length = len(expected)
            for query, n in [(1, 0), (1, 3), *((0, n) for n in sorted({0, 1, 2, length, length+1, length+4}))]:
                yield name, f'{path!r} {"query" if query else "buffer"} {n}', (
                    f'ok=part({directory},{arg},{json.dumps(expected)},{query},{n});')
