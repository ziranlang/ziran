"""Numeric host and service resolution without DNS or a service database."""


def declarations():
    for name in ('sys/socket.h', 'netinet/in.h', 'arpa/inet.h', 'netdb.h'):
        yield f'#include <{name}>'
    yield '''static int endpoint(struct addrinfo *a, int family, int type, int protocol,
            int port, const char *expected, const char *canonical, int flags) {
        if(!a || !a->ai_addr || a->ai_family!=family || a->ai_addr->sa_family!=family ||
           a->ai_socktype!=type || a->ai_protocol!=protocol || a->ai_flags!=flags ||
           (canonical ? !a->ai_canonname || strcmp(a->ai_canonname,canonical) : a->ai_canonname!=NULL))return 0;
        unsigned char bytes[16];if(inet_pton(family,expected,bytes)!=1)return 0;
        if(family==AF_INET){
            struct sockaddr_in *ip=(struct sockaddr_in *)a->ai_addr;
            return a->ai_addrlen==sizeof *ip && ip->sin_port==htons(port) && !memcmp(bytes,&ip->sin_addr,4);
        }
        struct sockaddr_in6 *ip=(struct sockaddr_in6 *)a->ai_addr;
        return a->ai_addrlen==sizeof *ip && ip->sin6_port==htons(port) && !ip->sin6_scope_id &&
               !ip->sin6_flowinfo && !memcmp(bytes,&ip->sin6_addr,16);
    }'''


def checks():
    start='''struct addrinfo h={0},*a=NULL;
        h.ai_flags=AI_NUMERICHOST|AI_NUMERICSERV;'''
    for value,family in [('192.0.2.14','AF_INET'),('2001:0db8:0:0::a','AF_INET6'),('::ffff:192.0.2.1','AF_INET6')]:
        yield 'getaddrinfo','UDP then TCP '+value,start+f'''
            h.ai_flags|=AI_CANONNAME;
            ok=!getaddrinfo("{value}","0053",&h,&a) &&
                endpoint(a,{family},SOCK_DGRAM,IPPROTO_UDP,53,"{value}","{value}",h.ai_flags) &&
                endpoint(a->ai_next,{family},SOCK_STREAM,IPPROTO_TCP,53,"{value}","{value}",h.ai_flags) &&
                !a->ai_next->ai_next; if(a)freeaddrinfo(a);'''
    for passive,ipv4,ipv6 in [(0,'127.0.0.1','::1'),('AI_PASSIVE','0.0.0.0','::')]:
        yield 'getaddrinfo','null host '+ipv6,start+f'''
            h.ai_flags|={passive};h.ai_socktype=SOCK_DGRAM;
            ok=!getaddrinfo(NULL,"65535",&h,&a) &&
                endpoint(a,AF_INET6,SOCK_DGRAM,IPPROTO_UDP,65535,"{ipv6}",NULL,h.ai_flags) &&
                endpoint(a->ai_next,AF_INET,SOCK_DGRAM,IPPROTO_UDP,65535,"{ipv4}",NULL,h.ai_flags) &&
                !a->ai_next->ai_next; if(a)freeaddrinfo(a);'''
    for t,p,typ,proto,port in [('SOCK_STREAM',0,'SOCK_STREAM','IPPROTO_TCP','"+7"'),
            (0,'IPPROTO_TCP','SOCK_STREAM','IPPROTO_TCP','" 7"'),
            (0,'IPPROTO_UDP','SOCK_DGRAM','IPPROTO_UDP','"7"'),
            ('SOCK_DGRAM',0,'SOCK_DGRAM','IPPROTO_UDP','NULL'),('SOCK_RAW',99,'SOCK_RAW',99,'NULL')]:
        yield 'getaddrinfo',f'filter type {t} protocol {p}',start+f'''
            h.ai_family=AF_INET;h.ai_socktype={t};h.ai_protocol={p};
            ok=!getaddrinfo("198.51.100.3",{port},&h,&a) &&
                endpoint(a,AF_INET,{typ},{proto},{0 if port=='NULL' else 7},"198.51.100.3",NULL,h.ai_flags) &&
                !a->ai_next; if(a)freeaddrinfo(a);'''
    yield 'getaddrinfo','numeric IPv6 scope',start+'''
        h.ai_family=AF_INET6;h.ai_socktype=SOCK_STREAM;h.ai_flags|=AI_CANONNAME;
        ok=!getaddrinfo("fe80::1%42","80",&h,&a) && a && !a->ai_next &&
            ((struct sockaddr_in6*)a->ai_addr)->sin6_scope_id==42 && !strcmp(a->ai_canonname,"fe80::1%42");
        if(a)freeaddrinfo(a);'''
    for label,node,service,hint,error in [
            ('missing host and service','NULL','NULL','','EAI_NONAME'),
            ('unsupported family','"::1"','"2"','h.ai_family=AF_UNIX;','EAI_FAMILY'),
            ('incompatible family','"::1"','"2"','h.ai_family=AF_INET;','EAI_NONAME'),
            ('invalid flags','"::1"','"2"','h.ai_flags|=AI_V4MAPPED;','EAI_BADFLAGS'),
            ('address in hints','"::1"','"2"','h.ai_addrlen=1;','EAI_BADHINTS'),
            ('conflicting protocol','"::1"','"2"','h.ai_socktype=SOCK_DGRAM;h.ai_protocol=IPPROTO_TCP;','EAI_BADHINTS'),
            ('packet type','"::1"','"2"','h.ai_socktype=SOCK_SEQPACKET;','EAI_SOCKTYPE'),
            ('raw service','"::1"','"2"','h.ai_socktype=SOCK_RAW;','EAI_SERVICE'),
            ('short IPv4','"127.1"','"4"','','EAI_NONAME'),
            ('non-numeric host','"test.invalid"','"4"','','EAI_NONAME'),
            ('empty service','"::1"','""','','EAI_NONAME'),
            ('negative service','"::1"','"-1"','','EAI_NONAME'),
            ('service name','"::1"','"http"','','EAI_NONAME'),
            ('service overflow','"::1"','"65536"','','EAI_SERVICE')]:
        result = 'a==&h' if node == service == 'NULL' else '!a'
        yield 'getaddrinfo',label,start+f'''{hint}a=&h;ok=getaddrinfo({node},{service},&h,&a)=={error} && {result};'''
    yield 'freeaddrinfo','separate lists own independent canonical names',start+'''
        struct addrinfo *other=NULL;h.ai_flags|=AI_CANONNAME;
        if(getaddrinfo("::1","10",&h,&a) || getaddrinfo("192.0.2.1","9",&h,&other))return 10;
        freeaddrinfo(a);
        ok=endpoint(other,AF_INET,SOCK_DGRAM,IPPROTO_UDP,9,"192.0.2.1","192.0.2.1",h.ai_flags);
        freeaddrinfo(other);'''
    yield 'freeaddrinfo','successive four-node lists',start+'''
        ok=1;for(int i=0;i<5;i++){
            a=NULL;if(getaddrinfo(NULL,"12",&h,&a))return 11;int count=0;
            for(struct addrinfo *p=a;p;p=p->ai_next)count++;
            freeaddrinfo(a);if(count!=4)ok=0;
        }'''
    setup='''struct sockaddr_in ip={0};ip.sin_family=AF_INET;ip.sin_port=htons(9876);
        inet_pton(AF_INET,"192.0.2.1",&ip.sin_addr);char host[20]="@",port[8]="@";
        int flags=NI_NUMERICHOST|NI_NUMERICSERV;'''
    for label,length,h,p,extra,error,hn,pn in [
            ('exact destinations',16,10,5,0,0,'192.0.2.1','9876'),
            ('short socket address',15,10,5,0,'EAI_FAMILY','@','@'),
            ('short host after service',16,9,5,0,'EAI_MEMORY','@','9876'),
            ('short service before host',16,10,4,0,'EAI_MEMORY','@','@'),
            ('numeric with required name',16,10,5,'NI_NAMEREQD','EAI_NONAME','@','9876'),
            ('zero host capacity',16,0,5,0,0,'@','9876'),('zero port capacity',16,10,0,0,0,'192.0.2.1','@')]:
        yield 'getnameinfo',label,setup+f'''
            ok=getnameinfo((struct sockaddr*)&ip,{length},host,{h},port,{p},flags|{extra})=={error} &&
               !strcmp(host,"{hn}") && !strcmp(port,"{pn}");'''
    for address,expected,scope in [('2001:0db8:0:0::a','2001:db8::a',0),('::1','::1%42',42),
            ('::ffff:192.0.2.1','::ffff:192.0.2.1',0)]:
        yield 'getnameinfo','IPv6 '+expected,f'''
            struct sockaddr_in6 ip={{0}};ip.sin6_family=AF_INET6;ip.sin6_scope_id={scope};
            char host[NI_MAXHOST];inet_pton(AF_INET6,"{address}",&ip.sin6_addr);
            ok=!getnameinfo((struct sockaddr*)&ip,sizeof ip,host,sizeof host,NULL,0,NI_NUMERICHOST) &&
               !strcmp(host,"{expected}");'''
