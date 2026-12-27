"""Bionic built-in accounts and multi-user application ID translation."""


def declarations():
    yield '#include <pwd.h>'
    yield '#include <grp.h>'
    yield '''static int user_ok(const struct passwd *p, const char *name, unsigned id, const char *dir) {
        return p && p->pw_name && strcmp(p->pw_name,name)==0 && p->pw_uid==id && p->pw_gid==id &&
               !p->pw_passwd && !p->pw_gecos && p->pw_dir && !strcmp(p->pw_dir,dir) &&
               p->pw_shell && p->pw_shell[0]=='/' && !strcmp(strrchr(p->pw_shell,'/'),"/sh");
    }
    static int group_ok(const struct group *g, const char *name, unsigned id) {
        return g && g->gr_name && !strcmp(g->gr_name,name) && g->gr_gid==id && !g->gr_passwd &&
               g->gr_mem && g->gr_mem[0] && !strcmp(g->gr_mem[0],name) && !g->gr_mem[1];
    }'''


def checks():
    common = [('root',0),('system',1000),('shell',2000),('inet',3003),('nobody',9999),
              ('overflowuid',65534),('u0_a0',10000),('u0_a9999',19999),('u3_a123',310123),
              ('u1_system',101000),('u2_i17',290017),('u0_i9999',99999)]
    extra = [('u0_a8_cache',20008),('u4_a5_ext',430005),('u3_a123_ext_cache',340123),('all_a10',50010)]
    for name, ident in common:
        home = '/data' if 10000 <= ident % 100000 <= 19999 or ident % 100000 >= 90000 else '/'
        for key, arg in [('getpwnam',f'"{name}"'), ('getpwuid',ident)]:
            yield key,name,f'ok=user_ok({key}({arg}),"{name}",{ident},"{home}");'
    for name, ident in common + extra:
        for key, arg in [('getgrnam',f'"{name}"'), ('getgrgid',ident)]:
            yield key,name,f'ok=group_ok({key}({arg}),"{name}",{ident});'
    for prefix, struct, first, second, checker, correct in [
            ('pw','passwd','uid','nam','user_ok','"u3_a123",310123,"/data"'),
            ('gr','group','gid','nam','group_ok','"u3_a123",310123')]:
        for end,arg in [(first,'310123'),(second,'"u3_a123"')]:
            key=f'get{prefix}{end}_r'
            setup=f'struct {struct} item,*p=&item;char buf[512];errno=EDOM;'
            yield key,'unaligned caller storage and preserved errno',setup+f'''
                int r={key}({arg},&item,buf+1,sizeof buf-1,&p);
                ok=!r && errno==EDOM && p==&item && {checker}(p,{correct}) &&
                    p->{prefix}_name>=buf+1 && p->{prefix}_name<buf+sizeof buf;'''
            yield key,'short destination resets result',setup+f'''
                ok={key}({arg},&item,buf,1,&p)==ERANGE && !p && errno==EDOM;'''
        for op in ['set','end']:
            key=f'{op}{prefix}ent'
            yield key,'restart after advancing twice',f'''
                set{prefix}ent(); if(!get{prefix}ent() || !get{prefix}ent()) return 17;
                {key}(); struct {struct} *p=get{prefix}ent();
                ok=p && !strcmp(p->{prefix}_name,"root"); end{prefix}ent();'''
        yield f'get{prefix}ent','ordered system records',f'''
            set{prefix}ent(); const char *names[]={{"root","daemon","bin","sys","system","radio"}};
            ok=1;for(int i=0;i<6;i++){{struct {struct} *p=get{prefix}ent();
                if(!p || strcmp(p->{prefix}_name,names[i]))ok=0;}} end{prefix}ent();'''
    yield 'getgrouplist','report capacity for primary group','''
        gid_t ids[2]={7,9};int n=0;ok=getgrouplist("u3_a123",310123,ids,&n)==-1 && n==1 && ids[0]==7;'''
    yield 'getgrouplist','write exactly the supplied primary group','''
        gid_t ids[2]={7,9};int n=2;ok=getgrouplist("u3_a123",310123,ids,&n)==1 && n==1 && ids[0]==310123 && ids[1]==9;'''
    for key,arg in [('getpwuid','20001'), ('getgrgid','150001'), ('getpwnam','"u0_a1_cache"'),
                    ('getpwnam','"u1_root"'), ('getgrnam','"all_a10000"'), ('getgrnam','"u1_a1_extra"')]:
        yield key,'reject '+arg, f'errno=0;ok=!{key}({arg}) && errno==ENOENT;'
    yield 'getpwnam','canonicalize leading zeros','''
        ok=user_ok(getpwnam("u00_a0001"),"u0_a1",10001,"/data");'''
    yield 'getgrnam','numeric application alias for cache group','''
        ok=group_ok(getgrnam("u2_a10001"),"u2_a1_cache",220001);'''
    yield 'getpwuid','OEM first range','''
        ok=user_ok(getpwuid(2900),"oem_2900",2900,"/");'''
    yield 'getgrgid','OEM second range','''
        ok=group_ok(getgrgid(5999),"oem_5999",5999);'''
    for key,struct,field,what,n,arg,missing in [
            ('getpwuid_r','passwd','pw_name','getpwuid(1001)',152,'110002','30000'),
            ('getpwnam_r','passwd','pw_name','getpwnam("radio")',152,'"u1_a2"','"u1_root"'),
            ('getgrgid_r','group','gr_name','getgrgid(1001)',88,'110002','150000'),
            ('getgrnam_r','group','gr_name','getgrnam("radio")',88,'"u1_a2"','"u1_root"')]:
        setup=f'''union {{ void *align; char buf[264]; }} storage;
            struct {struct} item,*p=&item;char *buf=storage.buf;
            size_t required=sizeof(void*)==8?{n}:{n-28};errno=EDOM;'''
        yield key,'exact aligned size and independent result',setup+f'''
            ok={key}({arg},&item,buf,required-1,&p)==ERANGE && !p &&
               !{key}({arg},&item,buf,required,&p) && errno==EDOM && p==&item &&
               {what} && !strcmp(p->{field},"u1_a2");'''
        yield key,'alignment takes space in the supplied buffer',setup+f'''
            ok={key}({arg},&item,buf+1,required,&p)==ERANGE && !p && errno==EDOM;'''
        yield key,'no matching record leaves a null result',setup+f'''
            ok={key}({missing},&item,buf,sizeof storage.buf,&p)==ENOENT && !p && errno==EDOM;'''
    yield 'getpwent','independent iteration during group enumeration','''
        setpwent();setgrent();ok=user_ok(getpwent(),"root",0,"/") && group_ok(getgrent(),"root",0) &&
            user_ok(getpwent(),"daemon",1,"/") && group_ok(getgrent(),"daemon",1);
        endpwent();endgrent();'''
    yield 'getgrent','lookup preserves group enumeration position','''
        setgrent();ok=group_ok(getgrent(),"root",0) && group_ok(getgrgid(1000),"system",1000) &&
            group_ok(getgrent(),"daemon",1);endgrent();'''
