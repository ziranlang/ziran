"""Read Android's hosts database from a private root without network traffic."""


def declarations():
    yield '#include <netdb.h>'
    yield '#include <arpa/inet.h>'
    yield '#include <unistd.h>'
    yield '#include <sched.h>'
    yield '#include <sys/stat.h>'
    yield '''
static int host_matches(struct hostent *h,int family,const char *text,const char *name){
    unsigned char bytes[16];
    return h && h->h_addrtype==family && h->h_length==(family==AF_INET?4:16) &&
           h->h_name && !strcmp(h->h_name,name) && h->h_addr_list && h->h_addr_list[0] &&
           !h->h_addr_list[1] && inet_pton(family,text,bytes)==1 &&
           !memcmp(h->h_addr_list[0],bytes,h->h_length);
}
static int fixture(void){
    if(mkdir("system",0700) || mkdir("system/etc",0700))return 0;
    FILE *f=fopen("system/etc/hosts","w");
    if(!f)return 0;
    int result=fputs("# private hosts\\n\\ninvalid address\\n203.0.113.7 first.test a b # comment\\n"
                     "2001:db8::a second.test v6\\n192.0.2.55 last.test\\n",f);
    return !fclose(f) && result>=0;
}
static int cleanup(void){
    endhostent();
    return !unlink("system/etc/hosts") && !rmdir("system/etc") && !rmdir("system");
}'''


START = '''
    if(!fixture())return 92;
    errno=71;h_errno=79;'''
END = '''
    if(!cleanup())return 93;'''
FIRST = 'host_matches(gethostent(),AF_INET,"203.0.113.7","first.test")'
SECOND = 'host_matches(gethostent(),AF_INET6,"2001:db8::a","second.test")'
LAST = 'host_matches(gethostent(),AF_INET,"192.0.2.55","last.test")'


def checks():
    for initial in (0, 71, 'ERANGE'):
        yield 'gethostent', f'unavailable hosts file with errno {initial}', f'''
            if(access(_PATH_HOSTS,F_OK)!=-1 || errno!=ENOENT)return 90;
            errno={initial};h_errno=79;
            ok=!gethostent() && errno==ENOENT && h_errno==NETDB_INTERNAL;
            endhostent();'''
        yield 'endhostent', f'close after failed read with errno {initial}', f'''
            if(gethostent() || h_errno!=NETDB_INTERNAL)return 91;
            errno={initial};h_errno=79;endhostent();endhostent();
            ok=errno=={initial} && h_errno==79 && !gethostent() &&
               errno==ENOENT && h_errno==NETDB_INTERNAL;'''
    for stay in (0, 1, 2, -1):
        yield 'sethostent', f'reopen missing file with stayopen {stay}', f'''
            errno=71;h_errno=79;sethostent({stay});
            ok=errno==ENOENT && h_errno==79 && !gethostent() &&
               errno==ENOENT && h_errno==NETDB_INTERNAL;
            endhostent();'''
    yield 'gethostent', 'skip comments, malformed records and empty lines', START + f'''
        ok={FIRST} && {SECOND} && {LAST} && !gethostent() && !gethostent();''' + END
    for index, (address, family, name, aliases) in enumerate([
            ('203.0.113.7', 'AF_INET', 'first.test', ['a', 'b']),
            ('2001:db8::a', 'AF_INET6', 'second.test', ['v6']),
            ('192.0.2.55', 'AF_INET', 'last.test', [])]):
        terms = ''.join(f' && h->h_aliases[{i}] && !strcmp(h->h_aliases[{i}],"{a}")'
                        for i, a in enumerate(aliases))
        yield 'gethostent', 'names and aliases of ' + name, START + f'''
            for(int i=0;i<{index};i++)if(!gethostent())return 94;
            struct hostent *h=gethostent();
            ok=host_matches(h,{family},"{address}","{name}") && h->h_aliases{terms} &&
               !h->h_aliases[{len(aliases)}];''' + END
    for stay in (0, 1):
        yield 'sethostent', f'rewind after partial read with stayopen {stay}', START + f'''
            if(!{FIRST} || !{SECOND})return 95;
            sethostent({stay});ok={FIRST} && {SECOND};''' + END
        yield 'sethostent', f'rewind at end with stayopen {stay}', START + f'''
            if(!{FIRST} || !{SECOND} || !{LAST} || gethostent())return 96;
            sethostent({stay});ok={FIRST};''' + END
        yield 'endhostent', f'next read starts at first record after close {stay}', START + f'''
            sethostent({stay});if(!{FIRST})return 97;
            endhostent();endhostent();ok={FIRST} && {SECOND};''' + END
