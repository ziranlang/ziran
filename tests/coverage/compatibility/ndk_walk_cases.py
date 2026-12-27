"""File tree traversal, depth, link treatment and callback termination."""


def declarations():
    yield '#include <ftw.h>'
    yield '''static int visits, visited, walk_flags, stop_walk;
    static int record_visit(const char *name,int mode,int kind,struct FTW *info) {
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
        if (info && (info->level!=depth || info->base!=base)) return 24;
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
                flags += ['FTW_PHYS', 'FTW_DEPTH', 'FTW_PHYS|FTW_DEPTH|FTW_MOUNT']
            for mode in flags:
                extra = ',' + mode if extended else ''
                for limit, stop in [(1, 0), (3, 2)]:
                    call = f'{op}{suffix}("tree",{cb},{limit}{extra})'
                    test = '==37 && visits==2' if stop else '==0 && visits==6 && visited==63'
                    yield op + suffix, f'{mode}, max descriptors {limit}, stop {stop}', start + f'''
                        walk_flags={mode}; stop_walk={stop};
                        ok={call}{test};''' + finish
            extra = ',0' if extended else ''
            yield op + suffix, 'reject zero descriptor budget', start + f'''
                errno=0;
                ok={op}{suffix}("tree",{cb},0{extra})==-1 && errno==EINVAL && !visits;''' + finish
