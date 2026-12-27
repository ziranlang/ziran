"""Check loopback against kernel data, keeping all host addresses out of reports."""


def declarations():
    yield '#include <net/if.h>'
    yield '#include <ifaddrs.h>'
    yield '#include <arpa/inet.h>'
    yield '''static int loopback_entry(const struct ifaddrs *p, int family) {
        if (!p->ifa_name || strcmp(p->ifa_name,"lo") || !(p->ifa_flags & IFF_LOOPBACK) ||
            !p->ifa_addr || p->ifa_addr->sa_family!=family || p->ifa_data) return 0;
        if (family==AF_PACKET) return p->ifa_netmask==NULL;
        if (!p->ifa_netmask || p->ifa_netmask->sa_family!=family) return 0;
        if (family==AF_INET) {
            const struct sockaddr_in *addr=(const struct sockaddr_in *)p->ifa_addr;
            const struct sockaddr_in *mask=(const struct sockaddr_in *)p->ifa_netmask;
            return !addr->sin_port && ntohl(addr->sin_addr.s_addr)==INADDR_LOOPBACK &&
                   ntohl(mask->sin_addr.s_addr)==0xff000000U;
        }
        const struct sockaddr_in6 *addr=(const struct sockaddr_in6 *)p->ifa_addr;
        const struct sockaddr_in6 *mask=(const struct sockaddr_in6 *)p->ifa_netmask;
        for (int i=0;i<16;i++) {
            if (addr->sin6_addr.s6_addr[i]!=(i==15) || mask->sin6_addr.s6_addr[i]!=255) return 0;
        }
        return !addr->sin6_port;
    }'''


def checks():
    yield 'if_nametoindex', 'loopback and repeated lookup', '''
        errno=EDOM; unsigned idx=if_nametoindex("lo");
        ok=idx>0 && errno==EDOM && if_nametoindex("lo")==idx && errno==EDOM;'''
    for name in ('', 'lo/invalid', '0123456789abcdef', '0123456789abcdefmore'):
        yield 'if_nametoindex', f'invalid name {name!r}', f'''
            errno=EDOM; ok=!if_nametoindex("{name}") && errno==ENODEV;'''
    yield 'if_indextoname', 'loopback zero padding and write boundary', '''
        unsigned idx=if_nametoindex("lo"); char out[IF_NAMESIZE+2]; memset(out,'!',sizeof out);
        errno=EDOM;
        ok=idx>0 && if_indextoname(idx,out+1)==out+1 && errno==EDOM && !strcmp(out+1,"lo") &&
           out[0]=='!' && out[IF_NAMESIZE+1]=='!';
        for (int i=3;i<=IF_NAMESIZE;i++) if (out[i]) ok=0;'''
    for idx in ('0', '0x7fffffff', '0xffffffffU'):
        yield 'if_indextoname', f'unknown index {idx} leaves output alone', f'''
            char out[IF_NAMESIZE]; memset(out,'!',sizeof out); errno=EDOM;
            ok=!if_indextoname({idx},out) && errno==ENODEV;
            for (int i=0;i<IF_NAMESIZE;i++) if (out[i]!='!') ok=0;'''
    yield 'if_nameindex', 'round trip loopback and check sentinel', '''
        unsigned idx=if_nametoindex("lo"); struct if_nameindex *list=if_nameindex();
        if (list) {
            int i=0, found=0;
            while (list[i].if_index && list[i].if_name) {
                if (list[i].if_index==idx && !strcmp(list[i].if_name,"lo")) found++;
                i++;
            }
            ok=found==1 && !list[i].if_name && !list[i].if_index;
            if_freenameindex(list);
        }'''
    yield 'if_nameindex', 'two independently owned snapshots', '''
        struct if_nameindex *a=if_nameindex(), *b=if_nameindex();
        if (a && b) {
            ok=a!=b && a->if_name && b->if_name && a->if_name!=b->if_name;
            if_freenameindex(a);
            ok=ok && b->if_index && if_nametoindex(b->if_name)==b->if_index;
            if_freenameindex(b);
        } else { if (a) if_freenameindex(a); if (b) if_freenameindex(b); }'''
    for family in ('AF_INET', 'AF_INET6', 'AF_PACKET'):
        yield 'getifaddrs', f'{family} loopback address and mask', f'''
            struct ifaddrs *list=NULL;
            if (!getifaddrs(&list)) {{
                for (struct ifaddrs *p=list;p;p=p->ifa_next) if (loopback_entry(p,{family})) ok=1;
                freeifaddrs(list);
            }}'''
    yield 'getifaddrs', 'live list survives freeing an independent list', '''
        struct ifaddrs *a=NULL, *b=NULL;
        if (!getifaddrs(&a) && !getifaddrs(&b) && a && b && a!=b) {
            freeifaddrs(a); a=NULL;
            for (struct ifaddrs *p=b;p;p=p->ifa_next) if (loopback_entry(p,AF_INET)) ok=1;
        }
        if (a) freeifaddrs(a);
        if (b) freeifaddrs(b);'''
