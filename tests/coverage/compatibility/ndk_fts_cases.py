"""Bionic file tree iterator behavior over deterministic, sorted fixtures."""


def declarations():
    yield '#include <errno.h>'
    yield '#include <fts.h>'
    yield '''static int order_fts(const FTSENT **a,const FTSENT **b) {
        return strcmp((*a)->fts_name,(*b)->fts_name);
    }
    static FTS *open_tree(int flags) {
        char *roots[]={"tree",NULL};
        return fts_open(roots,flags,order_fts);
    }
    static int take_entry(FTS *tree,const char *path,int kind,int level) {
        FTSENT *e=fts_read(tree);
        const char *slash=strrchr(path,'/');
        const char *name=slash ? slash+1 : path;
        return e && e->fts_info==kind && e->fts_level==level &&
               e->fts_namelen==strlen(name) && !strcmp(e->fts_name,name) &&
               e->fts_pathlen==strlen(path) && !strcmp(e->fts_path,path) &&
               !strcmp(e->fts_accpath,path) && e->fts_parent && e->fts_parent->fts_level==level-1;
    }
    static int at_end(FTS *tree) {
        errno=EINVAL;
        return !fts_read(tree) && !errno;
    }'''


def checks():
    start = 'if (!create_tree()) return 96;\n'
    opened = start + 'FTS *t=open_tree(FTS_PHYSICAL|FTS_NOCHDIR); if (!t) return 97;\n'
    root = opened + 'if (!take_entry(t,"tree",FTS_D,0)) return 98;\n'
    finish = 'if (fts_close(t) || !remove_tree()) return 99;'
    yield 'fts_open', 'unsupported option', start + '''
        errno=0;
        ok=!open_tree(0x8000) && errno==EINVAL && remove_tree();'''
    yield 'fts_open', 'sort multiple starting paths', start + '''
        char *paths[]={"tree/zulu","tree/alpha",NULL};
        FTS *t=fts_open(paths,FTS_PHYSICAL|FTS_NOCHDIR,order_fts);
        ok=t && take_entry(t,"tree/alpha",FTS_F,0) && take_entry(t,"tree/zulu",FTS_F,0) && at_end(t);
        ''' + finish
    yield 'fts_children', 'root list before traversal', opened + '''
        FTSENT *e=fts_children(t,0);
        ok=e && !e->fts_link && !strcmp(e->fts_name,"tree");''' + finish
    for mode in ('0', 'FTS_NAMEONLY'):
        check = ' && e->fts_info==kinds[i]' if mode == '0' else ''
        yield 'fts_children', f'sorted child list {mode}', root + f'''
            FTSENT *e=fts_children(t,{mode});
            const char *names[]={{"alpha","ref","sub","zulu"}};
            int kinds[]={{FTS_F,FTS_SL,FTS_D,FTS_F}};
            ok=1;
            for (int i=0;i<4 && ok;i++) {{
                ok=e && e->fts_level==1 && !strcmp(e->fts_name,names[i]){check};
                if (ok) e=e->fts_link;
            }}
            ok=ok && !e && take_entry(t,"tree/alpha",FTS_F,1);''' + finish
    yield 'fts_children', 'reject invalid instruction', root + '''
        errno=0; ok=!fts_children(t,77) && errno==EINVAL;''' + finish
    for mode in ('FTS_LOGICAL', 'FTS_PHYSICAL'):
        link = 'FTS_F' if mode == 'FTS_LOGICAL' else 'FTS_SL'
        yield 'fts_read', f'sorted traversal {mode}', start + f'''
            FTS *t=open_tree({mode}|FTS_NOCHDIR);
            ok=t && take_entry(t,"tree",FTS_D,0) && take_entry(t,"tree/alpha",FTS_F,1) &&
               take_entry(t,"tree/ref",{link},1) && take_entry(t,"tree/sub",FTS_D,1) &&
               take_entry(t,"tree/sub/hidden",FTS_F,2) && take_entry(t,"tree/sub",FTS_DP,1) &&
               take_entry(t,"tree/zulu",FTS_F,1) && take_entry(t,"tree",FTS_DP,0) && at_end(t);''' + finish
    yield 'fts_read', 'missing argument path reports entry error', '''
        char *paths[]={"absent",NULL};
        FTS *t=fts_open(paths,FTS_PHYSICAL|FTS_NOCHDIR,NULL);
        FTSENT *e=t ? fts_read(t) : NULL;
        ok=e && e->fts_info==FTS_NS && e->fts_errno==ENOENT && at_end(t) && !fts_close(t);'''
    yield 'fts_read', 'detect ancestor cycle', start + '''
        if (symlink("..","tree/sub/back")) return 100;
        FTS *t=open_tree(FTS_LOGICAL|FTS_NOCHDIR);
        FTSENT *e, *first=fts_read(t); int cycles=0,count=0;
        while ((e=fts_read(t)) && ++count<12) {
            if (e->fts_info==FTS_DC && e->fts_cycle==first && !strcmp(e->fts_name,"back")) ++cycles;
        }
        ok=count==8 && cycles==1 && !unlink("tree/sub/back");''' + finish
    yield 'fts_set', 'skip descendants and preserve user data', opened + '''
        FTSENT *e=fts_read(t);
        if (!e) return 101;
        e->fts_number=123; e->fts_pointer=&ok;
        ok=!fts_set(t,e,FTS_SKIP) && fts_read(t)==e && e->fts_info==FTS_DP &&
           e->fts_number==123 && e->fts_pointer==&ok && at_end(t);''' + finish
    yield 'fts_set', 'refresh after changing file length', root + '''
        FTSENT *e=fts_read(t);
        ok=e && e->fts_statp && e->fts_statp->st_size==5 && !truncate(e->fts_path,2) &&
           !fts_set(t,e,FTS_AGAIN) && fts_read(t)==e && e->fts_statp->st_size==2;''' + finish
    yield 'fts_set', 'follow link on request', root + '''
        if (!take_entry(t,"tree/alpha",FTS_F,1)) return 102;
        FTSENT *e=fts_read(t);
        ok=e && e->fts_info==FTS_SL && !fts_set(t,e,FTS_FOLLOW) &&
           fts_read(t)==e && e->fts_info==FTS_F && S_ISREG(e->fts_statp->st_mode);''' + finish
    yield 'fts_set', 'invalid instruction', opened + '''
        FTSENT *e=fts_read(t);
        errno=0; ok=e && fts_set(t,e,77)!=0 && errno==EINVAL;''' + finish
    yield 'fts_close', 'close before first read', opened + 'ok=!fts_close(t) && remove_tree();'
    yield 'fts_close', 'restore directory after partial traversal', start + '''
        char before[4096], after[4096];
        if (!getcwd(before,sizeof before)) return 103;
        FTS *t=open_tree(FTS_PHYSICAL);
        if (!t || !fts_read(t)) return 104;
        FTSENT *e=fts_read(t);
        ok=e && !strcmp(e->fts_accpath,"alpha") && getcwd(after,sizeof after) &&
           ends_in(after,"/tree") && !fts_close(t) && getcwd(after,sizeof after) &&
           !strcmp(before,after) && remove_tree();'''
