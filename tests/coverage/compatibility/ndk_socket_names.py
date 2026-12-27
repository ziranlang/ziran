"""Abstract AF_UNIX addresses and connection queues within one process."""


def declarations():
    yield '#include <sys/un.h>'
    yield '''static int local_address(int fd, struct sockaddr_un *a, socklen_t *n){
        memset(a,0,sizeof *a);a->sun_family=AF_UNIX;
        *n=sizeof *a;
        return bind(fd,(struct sockaddr *)a,sizeof(sa_family_t)) || getsockname(fd,(struct sockaddr *)a,n);
    }'''


def checks():
    for kind in ('SOCK_STREAM','SOCK_SEQPACKET','SOCK_DGRAM'):
        yield 'socket',kind+' unnamed descriptor and flags',f'''
            int fd=socket(AF_UNIX,{kind}|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
            struct sockaddr_un a;socklen_t n=sizeof a;
            ok=fd>=0 && fcntl(fd,F_GETFD)==FD_CLOEXEC && (fcntl(fd,F_GETFL)&O_NONBLOCK) &&
                !getsockname(fd,(struct sockaddr *)&a,&n) && n==sizeof(sa_family_t) && a.sun_family==AF_UNIX && !close(fd);'''
        yield 'bind',kind+' automatic abstract name',f'''
            int fd=socket(AF_UNIX,{kind},0);struct sockaddr_un a;socklen_t n;
            ok=fd>=0 && !local_address(fd,&a,&n) && a.sun_family==AF_UNIX && !a.sun_path[0] &&
                n==sizeof(sa_family_t)+6 && !close(fd);'''
    yield 'socket','unknown socket type bits','''
        errno=0;ok=socket(AF_UNIX,SOCK_STREAM|0x10000,0)==-1 && errno==EINVAL;'''
    yield 'socket','incompatible protocol','''
        errno=0;ok=socket(AF_UNIX,SOCK_DGRAM,99)==-1 && errno==EPROTONOSUPPORT;'''
    start='''int server=socket(AF_UNIX,SOCK_STREAM|SOCK_NONBLOCK,0), client=socket(AF_UNIX,SOCK_STREAM|SOCK_NONBLOCK,0);
        struct sockaddr_un a,b;struct sockaddr *addr=(struct sockaddr *)&a;char data[16]={0};
        socklen_t n,m=sizeof b;if(server<0 || client<0 || local_address(server,&a,&n))return 20;errno=0;'''
    end='''if(close(server) || close(client))return 21;'''
    yield 'bind','address is held through the final descriptor alias',start+'''
        int alias=dup(server);ok=alias>=0 && !close(server) && bind(client,addr,n)==-1 && errno==EADDRINUSE &&
            !close(alias) && !bind(client,addr,n) && !getsockname(client,(struct sockaddr *)&b,&m) && m==n &&
            !memcmp(&a,&b,n) && !close(client);'''
    yield 'bind','embedded zeros and trailing bytes are significant',start+'''
        a.sun_path[6]=0;a.sun_path[7]='q';n+=2;
        ok=!bind(client,addr,n) && !getsockname(client,(struct sockaddr *)&b,&m) && m==n && !memcmp(&a,&b,n);'''+end
    yield 'listen','unbound stream cannot listen',start+'''ok=listen(client,1)==-1 && errno==EINVAL;'''+end
    yield 'listen','datagram cannot listen',start.replace('SOCK_STREAM','SOCK_DGRAM')+'''
        ok=listen(server,1)==-1 && errno==EOPNOTSUPP;'''+end
    yield 'listen','SO_ACCEPTCONN follows listen and backlog changes',start+'''
        int v=0;m=sizeof v;ok=!listen(server,1) && !listen(server,3) &&
            !getsockopt(server,SOL_SOCKET,SO_ACCEPTCONN,&v,&m) && v==1;'''+end
    yield 'connect','bound endpoint is not yet listening',start+'''
        ok=connect(client,addr,n)==-1 && errno==ECONNREFUSED;'''+end
    yield 'connect','unknown abstract name',start+'''
        a.sun_path[6]='x';ok=connect(client,addr,n+1)==-1 && errno==ECONNREFUSED;'''+end
    listening=start+'''if(listen(server,2))return 22;'''
    yield 'accept','empty nonblocking listener',listening+'''ok=accept(server,NULL,NULL)==-1 && errno==EAGAIN;'''+end
    yield 'accept4','reject invalid flags',listening+'''ok=accept4(server,NULL,NULL,O_APPEND)==-1 && errno==EINVAL;'''+end
    yield 'accept','socket must be listening',start+'''ok=accept(server,NULL,NULL)==-1 && errno==EINVAL;'''+end
    for kind in ('SOCK_STREAM','SOCK_SEQPACKET'):
        connected=listening.replace('SOCK_STREAM',kind)+'''if(connect(client,addr,n))return 23;'''
        yield 'connect',kind+' queued data before accept',connected+'''
            struct pollfd p={server,POLLIN,0};if(write(client,"hello",5)!=5 || poll(&p,1,0)!=1 || p.revents!=POLLIN)return 24;
            int other=accept(server,NULL,NULL);ok=other>=0 && !poll(&p,1,0) && read(other,data,8)==5 &&
                write(other,"ok",2)==2 && read(client,data+5,8)==2 && !memcmp(data,"hellook",7) && !close(other);'''+end
        yield 'connect',kind+' duplicate connection',connected+'''ok=connect(client,addr,n)==-1 && errno==EISCONN;'''+end
        yield 'accept',kind+' anonymous peer and local address',connected+'''
            int other=accept(server,(struct sockaddr *)&b,&m);ok=other>=0 && m==sizeof(sa_family_t) &&
                b.sun_family==AF_UNIX && !(fcntl(other,F_GETFL)&O_NONBLOCK) && !fcntl(other,F_GETFD);
            m=sizeof b;ok=ok && !getsockname(other,(struct sockaddr *)&b,&m) && m==n && !memcmp(&a,&b,n) && !close(other);'''+end
        yield 'accept4',kind+' selected flags and peer address',connected+'''
            int other=accept4(server,NULL,NULL,SOCK_NONBLOCK|SOCK_CLOEXEC);ok=other>=0 &&
                (fcntl(other,F_GETFL)&O_NONBLOCK) && fcntl(other,F_GETFD)==FD_CLOEXEC &&
                !getpeername(client,(struct sockaddr *)&b,&m) && m==n && !memcmp(&a,&b,n) && !close(other);'''+end
    yield 'accept4','bound client address survives one-sided shutdown',listening+'''
        struct sockaddr_un c;socklen_t k;
        if(local_address(client,&c,&k) || connect(client,addr,n) || shutdown(client,SHUT_WR))return 25;
        int other=accept4(server,(struct sockaddr *)&b,&m,SOCK_NONBLOCK);
        ok=other>=0 && m==k && !memcmp(&b,&c,k) && !read(other,data,1) && !close(other);'''+end
    yield 'accept','queued connections preserve order',listening+'''
        int next=socket(AF_UNIX,SOCK_STREAM,0);
        if(next<0 || connect(client,addr,n) || connect(next,addr,n) || write(next,"2",1)!=1 || write(client,"1",1)!=1)return 26;
        int one=accept(server,NULL,NULL),two=accept(server,NULL,NULL);
        ok=one>=0 && two>=0 && read(one,data,1)==1 && read(two,data+1,1)==1 && !memcmp(data,"12",2) &&
            !close(one) && !close(two) && !close(next);'''+end
    datagrams=start.replace('SOCK_STREAM','SOCK_DGRAM')+'''
        struct sockaddr_un c;socklen_t k;if(local_address(client,&c,&k))return 27;'''
    yield 'sendto','named datagrams without connecting',datagrams+'''
        ok=sendto(client,"abc",3,0,addr,n)==3 && read(server,data,4)==3 && !memcmp(data,"abc",3) &&
            getpeername(client,(struct sockaddr *)&b,&m)==-1 && errno==ENOTCONN;'''+end
    yield 'recvfrom','round trip with a bound sender name',datagrams+'''
        ok=sendto(client,"abc",3,0,addr,n)==3 && recvfrom(server,data,6,0,(struct sockaddr *)&b,&m)==3 &&
            m==k && !memcmp(&c,&b,k) && sendto(server,"def",3,0,(struct sockaddr *)&b,m)==3 &&
            recvfrom(client,data+3,6,0,(struct sockaddr *)&b,&m)==3 && m==n && !memcmp(&a,&b,n) &&
            !memcmp(data,"abcdef",6);'''+end
    yield 'recvfrom','truncated address still reports full length',datagrams+'''
        m=sizeof(sa_family_t);memset(&b,77,sizeof b);
        ok=sendto(client,"a",1,0,addr,n)==1 && recvfrom(server,data,1,MSG_PEEK,(struct sockaddr *)&b,&m)==1 &&
            m==k && b.sun_family==AF_UNIX && b.sun_path[0]==77 && recvfrom(server,data,1,0,(struct sockaddr *)&b,&m)==1 &&
            !memcmp(&b,&c,k);'''+end
    yield 'connect','one-way datagram association and reply',datagrams+'''
        ok=!connect(client,addr,n) && !getpeername(client,(struct sockaddr *)&b,&m) && m==n && !memcmp(&a,&b,n) &&
            write(client,"ab",2)==2 && read(server,data,2)==2 && sendto(server,"c",1,0,(struct sockaddr *)&c,k)==1 &&
            recv(client,data+2,1,0)==1 && !memcmp(data,"abc",3);'''+end
    yield 'connect','datagram self-connect and disconnect',datagrams+'''
        struct sockaddr sa={0};sa.sa_family=AF_UNSPEC;
        ok=!connect(server,addr,n) && write(server,"ok",2)==2 && read(server,data,4)==2 && !memcmp(data,"ok",2) &&
            !connect(server,&sa,sizeof(sa_family_t)) && getpeername(server,(struct sockaddr *)&b,&m)==-1 && errno==ENOTCONN;'''+end
    yield 'sendto','stale datagram destination',datagrams+'''
        ok=!close(server) && sendto(client,"x",1,0,addr,n)==-1 && errno==ECONNREFUSED && !close(client);'''
    yield 'send','unconnected local datagram',datagrams+'''ok=send(client,"x",1,0)==-1 && errno==ENOTCONN;'''+end
    yield 'recvmsg','named sender and scatter receive',datagrams+'''
        struct iovec v[2]={{data,2},{data+3,2}};struct msghdr msg={0};
        msg.msg_iov=v;msg.msg_iovlen=2;msg.msg_name=&b;msg.msg_namelen=m;
        ok=sendto(client,"test",4,0,addr,n)==4 && recvmsg(server,&msg,0)==4 &&
            !memcmp(data,"te\\0st",5) && msg.msg_namelen==k && !memcmp(&b,&c,k);'''+end
    yield 'sendmsg','named destination and gather write',datagrams+'''
        struct iovec v[2]={{(void *)"he",2},{(void *)"llo",3}};struct msghdr msg={0};
        msg.msg_iov=v;msg.msg_iovlen=2;msg.msg_name=addr;msg.msg_namelen=n;
        ok=sendmsg(client,&msg,0)==5 && read(server,data,8)==5 && !memcmp(data,"hello",5);'''+end
    yield 'accept','listen readiness and edge notifications',listening+'''
        int q=epoll_create1(0);struct epoll_event e={0};e.events=EPOLLIN|EPOLLET;e.data.fd=server;
        if(q<0 || epoll_ctl(q,EPOLL_CTL_ADD,server,&e) || connect(client,addr,n))return 28;
        ok=epoll_wait(q,&e,1,0)==1 && e.data.fd==server && e.events==EPOLLIN && !epoll_wait(q,&e,1,0);
        int other=accept(server,NULL,NULL);ok=ok && other>=0 && !close(other) && !close(q);'''+end
    yield 'shutdown','read hangup edge is delivered once',listening+'''
        if(connect(client,addr,n))return 29;int other=accept(server,NULL,NULL);
        int q=epoll_create1(0);struct epoll_event e={0};e.events=EPOLLRDHUP|EPOLLET;e.data.fd=other;
        if(q<0 || other<0 || epoll_ctl(q,EPOLL_CTL_ADD,other,&e))return 30;
        ok=!epoll_wait(q,&e,1,0) && !shutdown(client,SHUT_WR) && epoll_wait(q,&e,1,0)==1 &&
            e.events==EPOLLRDHUP && e.data.fd==other && !epoll_wait(q,&e,1,0) && !close(other) && !close(q);'''+end
    yield 'connect','nonblocking full accept queue leaves client reusable',start+'''
        int c=socket(AF_UNIX,SOCK_STREAM|SOCK_NONBLOCK,0);
        if(c<0 || listen(server,0) || connect(client,addr,n))return 31;
        ok=connect(c,addr,n)==-1 && errno==EAGAIN;
        int first=accept(server,NULL,NULL);ok=ok && first>=0 && !connect(c,addr,n);
        int second=accept(server,NULL,NULL);ok=ok && second>=0 && !close(first) && !close(second) && !close(c);'''+end
    yield 'accept','client closes after sending before accept',listening+'''
        if(connect(client,addr,n) || write(client,"bye",3)!=3 || close(client))return 32;
        int other=accept4(server,NULL,NULL,SOCK_NONBLOCK);
        ok=other>=0 && read(other,data,4)==3 && !memcmp(data,"bye",3) && !read(other,data,1) && !close(other) && !close(server);'''
    yield 'bind','abstract names disappear when listener closes',listening+'''
        if(connect(client,addr,n))return 33;int other=accept(server,NULL,NULL);
        int again=socket(AF_UNIX,SOCK_STREAM,0);
        ok=other>=0 && again>=0 && !close(server) && !bind(again,addr,n) && write(client,"ok",2)==2 &&
            read(other,data,2)==2 && !memcmp(data,"ok",2) && !close(other) && !close(client) && !close(again);'''
    yield 'sendto','packet queued before sender closes retains source name',datagrams+'''
        ok=sendto(client,"xy",2,0,addr,n)==2 && !close(client) &&
            recvfrom(server,data,4,0,(struct sockaddr *)&b,&m)==2 && m==k && !memcmp(&b,&c,k) &&
            !memcmp(data,"xy",2) && !close(server);'''
