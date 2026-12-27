"""Exercise the pinned Bionic resolver ABI using a resolver-owned state object."""

import ndk_question_cases


def declarations():
    yield '''#include <arpa/nameser.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <resolv.h>
#include <stddef.h>
#include <unistd.h>
#ifdef __BIONIC__
/* Public ELF names absent from the NDK's reduced resolv.h. Obtain a real
 * per-thread resolver allocation instead of guessing the full ABI size. */
struct __res_state;
typedef struct __res_state *res_state;
extern res_state __res_get_state(void);
extern int __res_ninit(res_state);
extern int res_init(void);
extern int __res_isourserver(const struct sockaddr_in *);
extern const char *__hostalias(const char *);
extern const char *__res_hostalias(res_state,const char *,char *,size_t);
extern int __res_nmkquery(res_state,int,const char *,int,int,const u_char *,int,
                          const u_char *,u_char *,int);
#endif
/* Leading fields of __res_state from Bionic libc/dns/include/resolv_private.h.
 * Use memcpy for the prefix so access never aliases an unrelated struct. */
struct settings {
    unsigned netid;
    int retrans,retry;
    unsigned long options;
    int nscount;
    struct sockaddr_in first;
};
static int defaults(res_state state){
    struct settings s;
    memcpy(&s,state,sizeof s);
    return !s.netid && s.retrans==5 && s.retry==2 && s.options==0x800002c1UL &&
           s.nscount==1 && s.first.sin_family==AF_INET && s.first.sin_port==htons(53) &&
           s.first.sin_addr.s_addr==htonl(INADDR_ANY);
}
static void options(res_state state,unsigned long flags){
    memcpy((char *)state+offsetof(struct settings,options),&flags,sizeof flags);
}
static int aliases(void){
    FILE *f=fopen("aliases","w");
    if(!f)return 0;
    int n=fputs("short sample.invalid\\n",f);
    return !fclose(f) && n>=0 && !setenv("HOSTALIASES","aliases",1);
}'''


STATE = '''
    res_state state=__res_get_state();
    if(!state || __res_ninit(state) || !defaults(state))return 90;'''


def checks():
    yield '__res_ninit', 'initial state and repeated initialization', '''
        res_state state=__res_get_state();
        ok=state && !__res_ninit(state) && defaults(state) && !__res_ninit(state) && defaults(state);'''
    yield '__res_ninit', 'reset modified recursion and DNSSEC flags', STATE + '''
        options(state,0x80200281UL);
        ok=!defaults(state) && !__res_ninit(state) && defaults(state);'''
    for flag in (0, 1, 2, 3):
        yield 'res_init', f'global recursion independent of caller flags {flag}', STATE + f'''
            u_char packet[64];
            options(state,{0x80000281 | ((flag & 1)<<6) | ((flag & 2)<<20)}UL);
            ok=!res_init() && res_mkquery(0,"test.local",1,1,NULL,0,NULL,packet,sizeof packet)==28 &&
               packet[2]==1 && packet[3]==0 && !res_init();'''
        for opcode in (0, 1, 4):
            yield '__res_nmkquery', f'opcode {opcode} recursion and DNSSEC combination {flag}', STATE + f'''
                u_char packet[64],normal[64];memset(packet,73,sizeof packet);
                options(state,{0x80000281 | ((flag & 1)<<6) | ((flag & 2)<<20)}UL);
                int n=__res_nmkquery(state,{opcode},"test.local",1,1,NULL,0,NULL,packet,sizeof packet);
                int m=res_mkquery({opcode},"test.local",1,1,NULL,0,NULL,normal,sizeof normal);
                ok=n=={23 if opcode==1 else 28} && n==m && packet[n]==73 && packet[2]=={opcode*8+(flag&1)} &&
                   packet[3]=={(flag&2)*16} && !memcmp(packet+4,normal+4,n-4) && normal[2]=={opcode*8+1} && !normal[3];'''
    for name, label, body in ndk_question_cases.checks():
        if name == 'res_mkquery':
            yield '__res_nmkquery', label, STATE + body.replace('res_mkquery(', '__res_nmkquery(state,')
    for family in ('AF_INET', 'AF_INET6'):
        for addr in ('INADDR_ANY', 'INADDR_LOOPBACK', '0xc0000207u'):
            for port in (0, 53, 5353):
                yield '__res_isourserver', f'{family} {addr} port {port}', f'''
                    struct sockaddr_in a;memset(&a,0,sizeof a);
                    a.sin_family={family};a.sin_port=htons({port});a.sin_addr.s_addr=htonl({addr});
                    ok=__res_isourserver(&a)=={int(family=='AF_INET' and port==53)};'''
    for name in ('short', 'SHORT', 'sample.invalid', ''):
        yield '__hostalias', f'ignored alias {name!r}', f'''
            if(!aliases())return 91;
            errno=71;ok=__hostalias("{name}")==NULL && errno==71;
            if(unsetenv("HOSTALIASES") || unlink("aliases"))return 92;'''
        for capacity in (0, 1, 64):
            yield '__res_hostalias', f'ignored alias {name!r} capacity {capacity}', STATE + f'''
                if(!aliases())return 91;
                char dst[64],before[64];memset(dst,35,64);memset(before,35,64);errno=71;
                ok=!__res_hostalias(state,"{name}",dst,{capacity}) && errno==71 && !memcmp(dst,before,64);
                if(unsetenv("HOSTALIASES") || unlink("aliases"))return 92;'''
