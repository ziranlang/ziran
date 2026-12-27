"""Reverse lookups confined to records in the private Android hosts fixture."""

from ndk_hostfile_cases import END, START


def declarations():
    return ()


def checks():
    for address, family, n, name, aliases in [
            ('203.0.113.7', 'AF_INET', 4, 'first.test', ['a', 'b']),
            ('2001:db8::a', 'AF_INET6', 16, 'second.test', ['v6']),
            ('192.0.2.55', 'AF_INET', 4, 'last.test', [])]:
        start = START + f'''
            unsigned char address[16];
            if(inet_pton({family},"{address}",address)!=1)return 98;'''
        terms = ''.join(f' && h->h_aliases[{i}] && !strcmp(h->h_aliases[{i}],"{a}")'
                        for i, a in enumerate(aliases))
        valid = (f'host_matches(h,{family},"{address}","{name}") && h->h_aliases{terms} && '
                 f'!h->h_aliases[{len(aliases)}]')
        yield 'gethostbyaddr', 'address, canonical name and aliases ' + address, start + f'''
            struct hostent *h=gethostbyaddr(address,{n},{family});
            ok={valid} && h_errno==NETDB_SUCCESS;''' + END
        need = f'{len(aliases)+3}*sizeof(char *)+{n+len(name)+1+sum(len(a)+1 for a in aliases)}'
        # Bionic packs each record of the requested family before comparing
        # addresses. Reaching the last IPv4 record requires enough space for
        # first.test with both aliases, even though last.test is shorter.
        lengths = ['0', 'need-1', 'need', 'need+1', '256']
        if name == 'last.test':
            lengths.extend([need, need + '+1'])
            need = '5*sizeof(char *)+19'
        for size in lengths:
            yield 'gethostbyaddr_r', f'{address} buffer {size}', start + f'''
                union {{ char *align; char buf[264]; }} data;
                struct hostent record,*h=&record;int error=79;
                size_t need={need},size={size};memset(data.buf,0x5a,sizeof data.buf);
                errno=71;h_errno=79;
                int r=gethostbyaddr_r(address,{n},{family},&record,data.buf,size,&h,&error);
                ok=h_errno==79 && data.buf[size]==0x5a;
                if(size<need)ok=ok && r==ERANGE && !h && error==NETDB_INTERNAL && errno==ERANGE;
                else ok=ok && !r && h==&record && error==NETDB_SUCCESS && {valid} &&
                     h->h_addr_list==(char **)data.buf && h->h_aliases==h->h_addr_list+2 &&
                     h->h_addr_list[0]==data.buf+{len(aliases)+3}*sizeof(char *) &&
                     h->h_name==h->h_addr_list[0]+{n};''' + END
    for family, n, error in [('AF_INET', 1, 'EINVAL'), ('AF_INET6', 17, 'EINVAL'),
                             ('AF_UNSPEC', 4, 'EAFNOSUPPORT')]:
        yield 'gethostbyaddr', f'invalid {family} {n}', f'''
            unsigned char address[20]={{0}};errno=71;h_errno=79;
            ok=!gethostbyaddr(address,{n},{family}) && errno=={error} && h_errno==NETDB_INTERNAL;'''
        yield 'gethostbyaddr_r', f'invalid {family} {n}', f'''
            unsigned char address[20]={{0}};char buf[128];struct hostent rec,*h=&rec;int error=79;
            errno=71;h_errno=79;
            ok=gethostbyaddr_r(address,{n},{family},&rec,buf,sizeof buf,&h,&error)==-1 &&
               !h && errno=={error} && error==NETDB_INTERNAL && h_errno==79;'''
