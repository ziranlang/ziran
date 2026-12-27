"""Read the executing process's identifiers without assuming a particular account or PID."""


def declarations():
    yield '#include <unistd.h>'


def checks():
    for name in ('getpid', 'gettid'):
        yield name, 'stable identifier in the main thread', f'''
            errno=EDOM; pid_t id={name}();
            ok=id>0 && id=={name}() && id==getpid() && id==gettid() && errno==EDOM;'''
    yield 'getppid', 'parent differs from child', '''
        errno=EDOM; pid_t id=getppid(); ok=id>0 && id!=getpid() && id==getppid() && errno==EDOM;'''
    yield 'getpgrp', 'current process group', '''
        errno=EDOM; pid_t id=getpgrp(); ok=id>=0 && id==getpgid(0) && id==getpgid(getpid()) && errno==EDOM;'''
    for name in ('getpgid', 'getsid'):
        yield name, 'zero targets the caller', f'''
            errno=EDOM; pid_t id={name}(0); ok=id>=0 && id=={name}(getpid()) && errno==EDOM;'''
        yield name, 'missing process', f'errno=0; ok={name}(100000000)==-1 && errno==ESRCH;'
    for kind in ('uid', 'gid'):
        for name in ('get' + kind, 'gete' + kind, 'getres' + kind):
            yield name, 'real, effective and saved identifiers', f'''
                {kind}_t r=-1,e=-1,s=-1,r2=-1,e2=-1,s2=-1; errno=EDOM;
                ok=!getres{kind}(&r,&e,&s) && r==get{kind}() && e==gete{kind}() && s!=({kind}_t)-1 &&
                   !getres{kind}(&r2,&e2,&s2) && r==r2 && e==e2 && s==s2 && errno==EDOM;'''
    yield 'getgroups', 'query and read supplementary groups twice without overwriting the tail', '''
        int count=getgroups(0,NULL); if(count<0 || count>65536) return 73;
        gid_t *a=malloc((count+1)*sizeof *a),*b=malloc((count+1)*sizeof *b); if(!a || !b) return 74;
        a[count]=17; b[count]=31; errno=EDOM;
        ok=getgroups(count+1,a)==count && getgroups(count,b)==count && !memcmp(a,b,count*sizeof *a) &&
           a[count]==17 && b[count]==31 && errno==EDOM;
        if(count>1) ok=ok && getgroups(count-1,b)==-1 && errno==EINVAL;
        free(a); free(b);'''
    yield 'getgroups', 'negative size', 'gid_t g=99; ok=getgroups(-1,&g)==-1 && errno==EINVAL && g==99;'
