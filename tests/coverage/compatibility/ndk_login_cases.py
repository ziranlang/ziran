"""Check real-UID lookup, storage lifetime and observable Bionic utmp contracts."""


def declarations():
    yield '#include <unistd.h>'
    yield '#include <pwd.h>'
    yield '#include <utmp.h>'


ACCOUNT = '''
    struct passwd *user=getpwuid(getuid());
    if(!user || !user->pw_name || !user->pw_name[0] || strlen(user->pw_name)>120)return 90;
    char name[128];strcpy(name,user->pw_name);
    size_t n=strlen(name);errno=71;'''
RECORD = '''
    struct utmp entry,original;
    memset(&entry,0,sizeof entry);
    entry.ut_type=USER_PROCESS;entry.ut_pid=getpid();
    strcpy(entry.ut_user,"user");strcpy(entry.ut_line,"tty1");
    memcpy(&original,&entry,sizeof entry);errno=71;'''


def checks():
    yield 'getlogin', 'the real UID chooses the passwd record and its name storage', ACCOUNT + '''
        char *login=getlogin();
        ok=login==user->pw_name && login && !strcmp(login,name) && errno==71;'''
    for uid in (0, 1001, 2000, 10023):
        yield 'getlogin', f'refresh after lookup of UID {uid}', ACCOUNT + f'''
            if(!getpwuid({uid}))return 91;
            errno=71;char *login=getlogin();
            ok=login && !strcmp(login,name) && errno==71 && getlogin()==login;'''
    for size in ('0', '1', 'n-1', 'n', 'n+1', 'n+2', '128'):
        yield 'getlogin_r', 'buffer length ' + size, ACCOUNT + f'''
            unsigned char actual[130],expected[130];size_t size={size};
            memset(expected,0xa5,sizeof expected);memcpy(actual,expected,sizeof actual);
            if(size>n)memcpy(expected+1,name,n+1);
            ok=getlogin_r((char *)actual+1,size)==(size>n?0:ERANGE) && errno==71 &&
               !memcmp(actual,expected,sizeof actual);'''
    yield 'getlogin_r', 'a subsequent account lookup cannot invalidate the copy', ACCOUNT + '''
        char buf[128];
        ok=!getlogin_r(buf,sizeof buf) && getpwnam("radio") && !strcmp(buf,name);'''
    for path in ('', 'login.db', '/var/run/utmp', '/system/etc/utmp'):
        yield 'utmpname', f'reject {path!r} and keep the database empty', f'''
            errno=71;
            ok=utmpname("{path}")==-1 && errno==ENOTSUP && !getutent() && errno==ENOTSUP;'''
    for kind in ('EMPTY', 'LOGIN_PROCESS', 'USER_PROCESS', 'DEAD_PROCESS'):
        yield 'pututline', 'reject an unchanged record of type ' + kind, RECORD + f'''
            entry.ut_type={kind};original.ut_type={kind};
            ok=!pututline(&entry) && errno==71 && !memcmp(&entry,&original,sizeof entry) &&
               !getutent() && errno==71;'''
    for initial in (0, 71, 'ERANGE'):
        yield 'getutent', f'repeated empty reads with errno {initial}', f'''
            errno={initial};
            ok=!getutent() && !getutent() && errno=={initial};'''
        for name in ('setutent', 'endutent'):
            yield name, f'repeated calls with errno {initial} and no stored record', RECORD + f'''
                if(pututline(&entry))return 92;
                errno={initial};{name}();{name}();
                ok=errno=={initial} && !getutent() && errno=={initial} &&
                   !memcmp(&entry,&original,sizeof entry);'''
