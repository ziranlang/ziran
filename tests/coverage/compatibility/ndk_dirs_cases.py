"""Directory cursor, names, kinds, callbacks and ownership."""


def declarations():
    yield '#include <dirent.h>'
    yield '''#ifdef __ANDROID__
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif
static int create_tree(void) {
    return !mkdir("tree",0700) && !mkdir("tree/sub",0700) && put_file("tree/sub/hidden") &&
           put_file("tree/zulu") && put_file("tree/alpha") && !symlink("alpha","tree/ref");
}
static int remove_tree(void) {
    return !unlink("tree/ref") && !unlink("tree/zulu") && !unlink("tree/alpha") &&
           !unlink("tree/sub/hidden") && !rmdir("tree/sub") && !rmdir("tree");
}
static int item(const char *name,int type) {
    if (type==DT_DIR && !strcmp(name,".")) return 1;
    if (type==DT_DIR && !strcmp(name,"..")) return 2;
    if (type==DT_DIR && !strcmp(name,"sub")) return 4;
    if (type==DT_REG && !strcmp(name,"zulu")) return 8;
    if (type==DT_REG && !strcmp(name,"alpha")) return 16;
    if (type==DT_LNK && !strcmp(name,"ref")) return 32;
    return 0;
}'''
    for suffix in ('', '64'):
        yield f'''static int keep{suffix}(const struct dirent{suffix} *e) {{
            return e->d_type==DT_REG;
        }}
        static int reverse{suffix}(const struct dirent{suffix} **left, const struct dirent{suffix} **right) {{
            return strcmp((*right)->d_name,(*left)->d_name);
        }}'''


def checks():
    start = '''if (!create_tree()) return 40;
        DIR *dir=opendir("tree"); if (!dir) return 41;'''
    finish = '''if (closedir(dir) || !remove_tree()) return 42;'''
    for path, error in [('tree/alpha', 'ENOTDIR'), ('tree/missing', 'ENOENT')]:
        yield 'opendir', error, f'''
            if (!create_tree()) return 43;
            errno=0; ok=!opendir("{path}") && errno=={error};
            if (!remove_tree()) return 44;'''
    yield 'opendir', 'two independent cursors', start + '''
        DIR *other=opendir("tree"); if (!other) return 45;
        struct dirent *first=readdir(dir), *second=readdir(other);
        ok=first && second && first->d_ino==second->d_ino && !strcmp(first->d_name,second->d_name);
        if (closedir(other)) return 46;''' + finish
    yield 'closedir', 'close while entries remain', '''
        if (!create_tree()) return 47;
        DIR *dir=opendir("tree"); if (!dir) return 48;
        ok=readdir(dir)!=NULL && !closedir(dir) && remove_tree();'''
    for suffix in ('', '64'):
        kind = 'struct dirent' + suffix
        for reentrant in (False, True):
            op = 'readdir' + suffix + ('_r' if reentrant else '')
            read = (f'if ({op}(dir,&storage,&e) || (e && e!=&storage)) return 49;' if reentrant else
                    f'e={op}(dir);')
            yield op, 'exact immediate names, types and end of directory', start + f'''
                int count=0, seen=0; {kind} storage,*e;
                for (;;) {{
                    {read}
                    if (!e) break;
                    seen |= item(e->d_name,e->d_type);
                    if (!e->d_ino || ++count>6) return 50;
                }}
                {read}
                ok = e==NULL && seen==63 && count==6;''' + finish
        for offset in (0, 1, 3, 5):
            for op in ('seekdir', 'telldir'):
                yield op, f'cursor {offset} using readdir{suffix}', start + f'''
                    for (int i=0;i<{offset};i++) if (!readdir{suffix}(dir)) return 51;
                    long mark=telldir(dir);
                    {kind} *e=readdir{suffix}(dir); if (!e) return 52;
                    char name[256]; strcpy(name,e->d_name);
                    while (readdir{suffix}(dir)) {{}}
                    seekdir(dir,mark);
                    long again=telldir(dir);
                    e=readdir{suffix}(dir);
                    ok=mark==again && e && !strcmp(name,e->d_name);''' + finish
        yield 'rewinddir', f'restart after end, readdir{suffix}', start + f'''
            {kind} *e=readdir{suffix}(dir); if (!e) return 53;
            char name[256]; strcpy(name,e->d_name);
            while (readdir{suffix}(dir)) {{}}
            rewinddir(dir);
            e=readdir{suffix}(dir); ok=e && !strcmp(name,e->d_name);''' + finish
        for a, b, sign in [('aa', 'ab', '<'), ('same', 'same', '=='), ('a0', 'a', '>')]:
            yield 'alphasort' + suffix, a + ' vs ' + b, f'''
                {kind} left, right; strcpy(left.d_name,"{a}"); strcpy(right.d_name,"{b}");
                const {kind} *l=&left,*r=&right;
                ok=alphasort{suffix}(&l,&r) {sign} 0;'''
        for order in ('alphasort', 'reverse'):
            first, last = ('alpha', 'zulu') if order == 'alphasort' else ('zulu', 'alpha')
            yield 'scandir' + suffix, 'only files with ' + order, f'''
                if (!create_tree()) return 54;
                {kind} **entries=NULL;
                int n=scandir{suffix}("tree",&entries,keep{suffix},{order}{suffix});
                if (!remove_tree()) return 55;
                ok=n==2 && !strcmp(entries[0]->d_name,"{first}") && !strcmp(entries[1]->d_name,"{last}");
                for (int i=0;i<n;i++) free(entries[i]);
                free(entries);'''
        yield 'scandir' + suffix, 'all entries without callbacks', f'''
            if (!create_tree()) return 56;
            {kind} **entries=NULL;
            int n=scandir{suffix}("tree",&entries,NULL,NULL), seen=0;
            for (int i=0;i<n;i++) {{
                seen |= item(entries[i]->d_name,entries[i]->d_type);
                free(entries[i]);
            }}
            free(entries); ok = n==6 && seen==63 && remove_tree();'''
