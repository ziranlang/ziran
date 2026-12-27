"""Android name handling, borrowed storage and environment mutation."""


def declarations():
    yield '#include <unistd.h>'
    yield 'extern const char *__progname;'
    yield '''static int has(const char *name,const char *value){
        const char *s=getenv(name);
        return s && !strcmp(s,value);
    }'''


def checks():
    for program, name in [('worker','worker'), ('/a/b/tool','tool'),('dir//tool','tool'),('dir/',''), ('','')]:
        yield 'setprogname','base name of '+repr(program),f'''
            setprogname("{program}");ok=getprogname() && !strcmp(getprogname(),"{name}");'''
    yield 'getprogname','borrow the basename and observe later edits','''
        static char path[]="/tmp/task";setprogname(path);const char *s=getprogname();path[5]='m';
        ok=s==path+5 && getprogname()==s && !strcmp(s,"mask");'''
    yield 'getprogname','replace the previous name','''
        setprogname("a/one");const char *before=getprogname();setprogname("b/two");
        ok=!strcmp(before,"one") && !strcmp(getprogname(),"two");'''
    yield '__progname','exported name follows changes','''
        setprogname("path/app");ok=__progname && !strcmp(__progname,"app") && __progname==getprogname();
        setprogname("runner");ok=ok && !strcmp(__progname,"runner") && __progname==getprogname();'''
    yield 'setenv','copy both name and value before caller mutation','''
        char key[]="ZXVAR", val[]="test";if(setenv(key,val,1))return 15;
        key[0]='Y';val[0]='b';ok=has("ZXVAR","test") && !getenv("YXVAR") && !unsetenv("ZXVAR");'''
    for value in ('', 'abc', '=first=second', 'λ漢字', 'a b c'):
        yield 'setenv','round trip '+repr(value),f'''
            ok=!setenv("ZXVAR","{value}",1) && has("ZXVAR","{value}") && !unsetenv("ZXVAR");'''
    yield 'setenv','nonzero overwrite and preserve on zero','''
        ok=!setenv("ZXVAR","a",0) && !setenv("ZXVAR","b",0) && has("ZXVAR","a") &&
            !setenv("ZXVAR","abc",-1) && has("ZXVAR","abc") && !unsetenv("ZXVAR");'''
    yield 'setenv','value borrowed from the variable being replaced','''
        if(setenv("ZXVAR","abc",1))return 16;
        ok=!setenv("ZXVAR",getenv("ZXVAR")+1,1) && has("ZXVAR","bc") && !unsetenv("ZXVAR");'''
    for name in ('setenv','unsetenv'):
        for key in ('','a=b','='):
            args='"'+key+'"'+(',"test",1' if name=='setenv' else '')
            yield name,'invalid name '+repr(key),f'errno=0;ok={name}({args})==-1 && errno==EINVAL;'
    yield 'unsetenv','prefixes are distinct, absent removal succeeds','''
        ok=!setenv("ZXVAR","a",1) && !setenv("ZXVAR2","b",1) && !unsetenv("ZXVAR") &&
           !getenv("ZXVAR") && has("ZXVAR2","b") && !unsetenv("ZXVAR") && !unsetenv("ZXVAR2");'''
    for item in ('', '=bad','MISSING'):
        yield 'putenv','invalid assignment '+repr(item),f'''char s[]="{item}";errno=0;
            ok=putenv(s)==-1 && errno==EINVAL;'''
    yield 'putenv','reuse caller buffer and follow name and value changes','''
        char s[]="ZXVAR=abc"; if(putenv(s))return 17;
        ok=getenv("ZXVAR")==s+6;s[6]='Q';ok=ok && has("ZXVAR","Qbc");s[4]='S';
        ok=ok && !getenv("ZXVAR") && has("ZXVAS","Qbc") && !unsetenv("ZXVAS");'''
    yield 'putenv','replace caller buffer without modifying it','''
        char a[]="ZXVAR=x",b[]="ZXVAR=y";
        ok=!putenv(a) && !putenv(b) && getenv("ZXVAR")==b+6 && !strcmp(a,"ZXVAR=x") &&
           !setenv("ZXVAR","other",0) && getenv("ZXVAR")==b+6 && !setenv("ZXVAR","z",1) &&
           has("ZXVAR","z") && !strcmp(b,"ZXVAR=y") && !unsetenv("ZXVAR");'''
    yield 'clearenv','clear borrowed and owned entries without modifying caller storage','''
        char a[]="ZXVAR=x";ok=!putenv(a) && !setenv("ZXVAR2","value",1) && !clearenv() &&
            !getenv("ZXVAR") && !getenv("ZXVAR2") && !strcmp(a,"ZXVAR=x") && !clearenv();'''
    yield 'clearenv','repopulate after clearing','''
        ok=!setenv("ZXVAR","new",0) && has("ZXVAR","new") && !clearenv() && !getenv("ZXVAR");'''
    yield 'unsetenv','name comes from the stored value','''
        if(setenv("ZXVAR","ZXVAR",1))return 18;
        ok=!unsetenv(getenv("ZXVAR")) && !getenv("ZXVAR");'''
    yield 'putenv','two live buffers renamed to one key are removed together','''
        char x[]="ZXVAR=a", y[]="ZXVAS=b";
        if(putenv(x) || putenv(y))return 19;
        y[4]='R';ok=!unsetenv("ZXVAR") && !getenv("ZXVAR") && !getenv("ZXVAS");'''
