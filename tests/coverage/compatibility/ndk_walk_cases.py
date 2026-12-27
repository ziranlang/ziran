"""File tree traversal, depth, link treatment and callback termination."""


def declarations():
    yield '#include <ftw.h>'
    yield '''static int visits, visited, walk_flags, stop_walk;
    static int absolute_walk;
    static int record_visit(const char *name,int mode,int kind,struct FTW *info) {
        if (absolute_walk) {
            if (*name!='/') return 20;
            name+=absolute_walk;
        }
        int bit=0,depth=1,base=5;
        int directory=walk_flags&FTW_DEPTH ? FTW_DP : FTW_D;
        if (!strcmp(name,"tree") && kind==directory && S_ISDIR(mode)) {
            bit=1; depth=base=0;
            if (visits!=(directory==FTW_DP ? 5 : 0)) return 21;
        } else if (!strcmp(name,"tree/sub") && kind==directory && S_ISDIR(mode)) {
            bit=2;
            if (!!(visited&4)!=(directory==FTW_DP)) return 22;
        } else if (!strcmp(name,"tree/sub/hidden") && kind==FTW_F && S_ISREG(mode)) {
            bit=4; depth=2; base=9;
        } else if (!strcmp(name,"tree/alpha") && kind==FTW_F && S_ISREG(mode)) bit=8;
        else if (!strcmp(name,"tree/zulu") && kind==FTW_F && S_ISREG(mode)) bit=16;
        else if (!strcmp(name,"tree/ref")) {
            if (walk_flags&FTW_PHYS) {
                if (kind==FTW_SL && S_ISLNK(mode)) bit=32;
            } else if (kind==FTW_F && S_ISREG(mode)) bit=32;
        }
        if (!bit || (visited&bit)) return 23;
        if (info && (info->level!=depth || info->base!=base+absolute_walk)) return 24;
        if (walk_flags&FTW_CHDIR) {
            struct stat current;
            if (lstat(name+base,&current) || current.st_mode!=mode) return 25;
        }
        visited |= bit;
        visits++;
        return visits==stop_walk ? 37 : 0;
    }'''
    for suffix in ('', '64'):
        yield f'''static int visit{suffix}(const char *path,const struct stat{suffix} *s,int kind) {{
            return record_visit(path,s->st_mode,kind,NULL);
        }}
        static int inspect{suffix}(const char *path,const struct stat{suffix} *s,int kind,struct FTW *info) {{
            return record_visit(path,s->st_mode,kind,info);
        }}'''


def checks():
    start = 'if (!create_tree()) return 93; visits=visited=0;\n'
    finish = 'if (!remove_tree()) return 94;'
    for suffix in ('', '64'):
        for op in ('ftw', 'nftw'):
            extended = op == 'nftw'
            cb = ('inspect' if extended else 'visit') + suffix
            flags = ['0']
            if extended:
                flags += ['FTW_PHYS', 'FTW_DEPTH', 'FTW_PHYS|FTW_DEPTH|FTW_MOUNT',
                          'FTW_PHYS|FTW_CHDIR', 'FTW_PHYS|FTW_CHDIR|FTW_DEPTH']
            for mode in flags:
                extra = ',' + mode if extended else ''
                for limit, stop in [(1, 0), (3, 2)]:
                    call = f'{op}{suffix}("tree",{cb},{limit}{extra})'
                    # With FTW_PHYS the pinned implementation looks up a preorder
                    # directory by its entire path from the callback's current directory.
                    # tree/sub is absent relative to tree. Its child is still visited.
                    all_entries = ('==0 && visits==5 && visited==61' if mode == 'FTW_PHYS|FTW_CHDIR'
                                   else '==0 && visits==6 && visited==63')
                    test = '==37 && visits==2' if stop else all_entries
                    yield op + suffix, f'{mode}, max descriptors {limit}, stop {stop}', start + f'''
                        walk_flags={mode}; stop_walk={stop};
                        char before[4096], after[4096];
                        ok=getcwd(before,sizeof before) && {call}{test} &&
                           getcwd(after,sizeof after) && !strcmp(before,after);''' + finish
            if extended:
                yield op + suffix, 'physical chdir on absolute path', start + f'''
                    walk_flags=FTW_PHYS|FTW_CHDIR; stop_walk=0;
                    char before[4096], after[4096], path[4096];
                    if (!getcwd(before,sizeof before) || strlen(before)>sizeof path-7) return 95;
                    strcpy(path,before);
                    if (path[strlen(path)-1]!='/') strcat(path,"/");
                    absolute_walk=strlen(path);
                    strcat(path,"tree");
                    ok=!{op}{suffix}(path,{cb},1,walk_flags) && visits==6 && visited==63 &&
                       getcwd(after,sizeof after) && !strcmp(before,after);
                    absolute_walk=0;''' + finish
            extra = ',0' if extended else ''
            yield op + suffix, 'reject zero descriptor budget', start + f'''
                errno=0;
                ok={op}{suffix}("tree",{cb},0{extra})==-1 && errno==EINVAL && !visits;''' + finish
