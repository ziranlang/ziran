"""Built-in Bionic service records and numeric-host service selection."""


def declarations():
    yield '#include <arpa/inet.h>'
    yield '#include <netdb.h>'
    yield '''static int matches(struct servent *s,const char *name,int port,const char *protocol) {
        return s && !strcmp(s->s_name,name) && s->s_port==htons(port) && !strcmp(s->s_proto,protocol);
    }'''


def checks():
    for port,name,proto,chosen in [(7,'echo',None,'tcp'), (21,'ftp','tcp','tcp'), (21,'fsp','udp','udp'),
                                   (53,'domain','udp','udp'), (80,'http',None,'tcp'), (443,'https','tcp','tcp'),
                                   (60179,'fido',None,'tcp')]:
        p = f'"{proto}"' if proto else 'NULL'
        args = f'"{name}",{port},"{chosen}"'
        yield 'getservbyname', f'{name} {p}', f'ok=matches(getservbyname("{name}",{p}),{args});'
        yield 'getservbyport', f'{port} {p}', f'ok=matches(getservbyport(htons({port}),{p}),{args});'
    for name,proto in [('www','tcp'),('sink','tcp'),('HTTP','tcp'),('http','TCP'),
                       ('ftp','udp'),('missing-service','tcp'),('','udp')]:
        yield 'getservbyname', f'reject {name} {proto}', f'ok=!getservbyname("{name}","{proto}");'
    for port,proto in [('htons(1)','"udp"'),('htons(53)','"TCP"'),('htons(80)+65536','NULL'),
                       ('htons(65333)','NULL'),('-1','NULL')]:
        yield 'getservbyport', f'reject {port} {proto}', f'ok=!getservbyport({port},{proto});'
    yield 'getservbyname','alias list terminated by null','''
        struct servent *s=getservbyname("discard","tcp");
        ok=matches(s,"discard",9,"tcp") && s->s_aliases && !strcmp(s->s_aliases[0],"sink") &&
            !strcmp(s->s_aliases[1],"null") && !s->s_aliases[2];'''
    yield 'getservbyport','shared result storage','''
        struct servent *a=getservbyname("http",NULL),*b=getservbyport(htons(22),NULL);
        ok=a==b && matches(a,"ssh",22,"tcp");'''
    for stay in [0,1]:
        yield 'setservent',f'rewind stay_open={stay}',f'''
            setservent(0);getservent();getservent();setservent({stay});
            ok=matches(getservent(),"tcpmux",1,"tcp") && matches(getservent(),"echo",7,"tcp");'''
    yield 'endservent','restart after close','''
        setservent(1);getservent();getservent();endservent();ok=matches(getservent(),"tcpmux",1,"tcp");'''
    yield 'getservent','queries preserve position','''
        setservent(0);getservent();getservbyname("ftp",NULL);getservbyport(htons(21),"udp");
        ok=matches(getservent(),"echo",7,"tcp") && matches(getservent(),"echo",7,"udp");'''
    yield 'getservent','all entries and stable end','''
        setservent(0);int n=0;struct servent *s=NULL;
        while(n<545 && (s=getservent()))n++;
        ok=n==545 && matches(s,"fido",60179,"tcp") && !getservent() && !getservent();endservent();'''
