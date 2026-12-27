"""Resolve numeric literals without external DNS or any hosts file entries."""

from ipaddress import ip_address


def declarations():
    yield '#include <netdb.h>'
    yield '''static int record_ok(const struct hostent *p, const char *name, int family,
                                  const unsigned char *address, int length) {
        return p && p->h_name && !strcmp(p->h_name,name) && p->h_addrtype==family &&
               p->h_length==length && p->h_aliases && !p->h_aliases[0] && p->h_addr_list &&
               p->h_addr && !p->h_addr_list[1] && !memcmp(p->h_addr,address,length);
    }'''


def checks():
    storage = '''union { void *align; char bytes[128]; } space;
        char *buf=space.bytes; memset(buf,77,sizeof space.bytes);
        struct hostent record,*answer=&record;
        int error=99; h_errno=TRY_AGAIN; errno=0;'''
    for name in ('192.0.2.17', '0.0.0.0', '127.0.0.1', '255.255.255.255',
                 '2001:0DB8:0:0::a', '::ffff:192.0.2.2', '::1', '::',
                 'ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff'):
        address = ip_address(name).packed
        length = len(address)
        family = 'AF_INET' if length == 4 else 'AF_INET6'
        fields = f'"{name}",{family},expected,{length}'
        setup = 'unsigned char expected[]={' + ','.join(map(str, address)) + '};'
        for key in ('gethostbyname', 'gethostbyname2'):
            if key == 'gethostbyname' and length != 4:
                continue
            args = 'input' + (',' + family if key == 'gethostbyname2' else '')
            start = setup + f'char input[]="{name}";'
            yield key, name + ' copied name and network bytes', start + f'''
                h_errno=TRY_AGAIN; struct hostent *p={key}({args}); input[0]='X';
                ok=h_errno==NETDB_SUCCESS && record_ok(p,{fields});'''
            key += '_r'
            start += storage + f'size_t required=3*sizeof(char*)+{length}+sizeof input;'
            for label, size in [('exact fit', 'required'), ('one byte short', 'required-1'),
                                ('empty buffer', '0')]:
                call = start + f'''size_t size={size};
                    int r={key}({args},&record,buf,size,&answer,&error); input[0]='X';
                    ok=buf[size]==77 && h_errno==TRY_AGAIN && '''
                if size == 'required':
                    check = f'''r==0 && answer==&record && error==NETDB_SUCCESS &&
                        record_ok(answer,{fields}) && (char*)answer->h_addr_list==buf &&
                        (char*)answer->h_aliases==buf+2*sizeof(char*) &&
                        answer->h_addr==buf+3*sizeof(char*) && answer->h_name==answer->h_addr+{length};'''
                else:
                    check = 'r==ERANGE && errno==ERANGE && !answer && error==NETDB_INTERNAL;'
                yield key, name + ' ' + label, call + check
    for family in ('AF_UNSPEC', 'AF_UNIX', '-1', '77'):
        yield 'gethostbyname2', 'invalid family ' + family, f'''
            errno=0; h_errno=TRY_AGAIN;
            ok=!gethostbyname2("192.0.2.17",{family}) && errno==EAFNOSUPPORT && h_errno==NETDB_INTERNAL;'''
        for size in (0, 128):
            yield 'gethostbyname2_r', f'invalid family {family}, size {size}', storage + f'''
                int r=gethostbyname2_r("192.0.2.17",{family},&record,buf,{size},&answer,&error);
                ok=r==-1 && errno==EAFNOSUPPORT && !answer && error==NETDB_INTERNAL &&
                   h_errno==TRY_AGAIN && buf[0]==77;'''
    yield 'gethostbyname', 'static record replaced by explicit family lookup', '''
        struct hostent *p=gethostbyname("192.0.2.17");
        struct hostent *q=gethostbyname2("::1",AF_INET6);
        ok=p && p==q && p->h_addrtype==AF_INET6 && !strcmp(p->h_name,"::1");'''
    yield 'gethostbyname_r', 'separate records survive a subsequent lookup', storage + '''
        struct hostent second,*other=NULL; char next[128];
        int r=gethostbyname_r("192.0.2.17",&record,buf,128,&answer,&error);
        int s=gethostbyname2_r("::1",AF_INET6,&second,next,128,&other,&error);
        ok=!r && !s && answer==&record && other==&second && !strcmp(answer->h_name,"192.0.2.17") &&
           !strcmp(other->h_name,"::1") && answer->h_addr[3]==17 && other->h_addr[15]==1;'''
