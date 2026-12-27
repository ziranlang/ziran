"""Connected local byte streams, packet queues and half-close behavior."""


def declarations():
    for header in ('unistd.h', 'fcntl.h', 'sys/socket.h', 'sys/uio.h', 'poll.h', 'sys/epoll.h'):
        yield f'#include <{header}>'
    yield '''extern ssize_t __sendto_chk(int,const void *,size_t,size_t,int,const struct sockaddr *,socklen_t);
        extern ssize_t __recvfrom_chk(int,void *,size_t,size_t,int,struct sockaddr *,socklen_t *);'''


def checks():
    start = '''int s[2]; char buf[32]={0}; int val=-1; socklen_t len=sizeof val;
        if(socketpair(AF_UNIX,SOCK_STREAM|SOCK_NONBLOCK,0,s))return 10; errno=0;'''
    end = '''if(close(s[0]) || close(s[1]))return 11;'''
    for kind in ('SOCK_STREAM','SOCK_DGRAM','SOCK_SEQPACKET'):
        for flags in ('0','SOCK_CLOEXEC','SOCK_NONBLOCK','SOCK_CLOEXEC|SOCK_NONBLOCK'):
            yield 'socketpair', kind+' with '+flags, f'''int s[2];int flags={flags};
                ok=!socketpair(AF_UNIX,{kind}|flags,0,s) && s[0]!=s[1];
                for(int i=0;i<2 && ok;i++){{int type=0;socklen_t n=sizeof type;
                    ok=(fcntl(s[i],F_GETFL)&(O_ACCMODE|O_NONBLOCK))==(O_RDWR|(flags&SOCK_NONBLOCK)) &&
                        fcntl(s[i],F_GETFD)==((flags&SOCK_CLOEXEC)?FD_CLOEXEC:0) &&
                        !getsockopt(s[i],SOL_SOCKET,SO_TYPE,&type,&n) && n==sizeof type && type=={kind};}}
                if(ok && (close(s[0]) || close(s[1])))return 12;'''
        setup=start.replace('SOCK_STREAM',kind)
        yield 'send',kind+' bidirectional data and descriptor I/O',setup+'''
            ok=send(s[0],"abc",3,0)==3 && write(s[1],"xy",2)==2 && read(s[1],buf,8)==3 &&
                recv(s[0],buf+3,8,0)==2 && !memcmp(buf,"abcxy",5);'''+end
        yield 'recv',kind+' peek then consume',setup+'''
            ok=send(s[1],"hello",5,0)==5 && recv(s[0],buf,2,MSG_PEEK)==2 &&
                recv(s[0],buf+2,8,0)==5 && !memcmp(buf,"hehello",7) &&
                recv(s[0],buf,1,0)==-1 && errno==EAGAIN;'''+end
        yield 'sendto',kind+' connected destination',setup+'''
            ok=sendto(s[0],"a\\0b",3,MSG_NOSIGNAL,NULL,0)==3 && recv(s[1],buf,4,0)==3 &&
                !memcmp(buf,"a\\0b",3);'''+end
        yield 'recvfrom',kind+' anonymous peer name',setup+'''
            struct sockaddr a;len=sizeof a;
            ok=write(s[0],"test",4)==4 && recvfrom(s[1],buf,4,0,&a,&len)==4 && !len &&
                !memcmp(buf,"test",4);'''+end
        for name in ('getpeername','getsockname'):
            yield name,kind+' family with no bound path',setup+f'''
                struct sockaddr a;memset(&a,35,sizeof a);len=sizeof a;
                ok=!{name}(s[0],&a,&len) && len==sizeof(sa_family_t) && a.sa_family==AF_UNIX && a.sa_data[0]==35;'''+end
        if kind=='SOCK_STREAM':
            yield 'recv','combine writes and preserve unread tail',setup+'''
                ok=send(s[0],"abc",3,0)==3 && send(s[0],"de",2,0)==2 &&
                    recv(s[1],buf,4,MSG_WAITALL)==4 && recv(s[1],buf+4,3,0)==1 && !memcmp(buf,"abcde",5);'''+end
            continue
        yield 'recv',kind+' discard unread packet tail',setup+'''
            ok=write(s[0],"first",5)==5 && write(s[0],"ok",2)==2 &&
                recv(s[1],buf,2,0)==2 && recv(s[1],buf+2,8,0)==2 && !memcmp(buf,"fiok",4);'''+end
        yield 'recv',kind+' MSG_TRUNC reports complete packet length',setup+'''
            ok=send(s[0],"hello",5,0)==5 && recv(s[1],buf,2,MSG_PEEK|MSG_TRUNC)==5 &&
                recv(s[1],buf+2,1,MSG_TRUNC)==5 && !memcmp(buf,"heh",3) &&
                recv(s[1],buf,8,0)==-1 && errno==EAGAIN;'''+end
        yield 'send',kind+' zero byte packet is readable',setup+'''
            struct pollfd p={s[1],POLLIN,0};ok=!send(s[0],"",0,0) && poll(&p,1,0)==1 &&
                p.revents==POLLIN && !recv(s[1],buf,1,0) && !poll(&p,1,0);'''+end
    for kind,protocol,error in [('SOCK_STREAM|0x10000',0,'EINVAL'),('SOCK_STREAM',99,'EPROTONOSUPPORT'),('SOCK_STREAM',-1,'EPROTONOSUPPORT')]:
        yield 'socketpair',f'invalid type or protocol {kind} {protocol}', f'''
            int s[2];errno=0;ok=socketpair(AF_UNIX,{kind},{protocol},s)==-1 && errno=={error};'''
    yield 'shutdown','half close drains buffered data before EOF',start+'''
        struct pollfd p={s[1],POLLIN|POLLRDHUP,0};
        ok=write(s[0],"end",3)==3 && !shutdown(s[0],SHUT_WR) && poll(&p,1,0)==1 &&
            (p.revents&POLLRDHUP) && read(s[1],buf,8)==3 && !read(s[1],buf+3,1) &&
            write(s[1],"ok",2)==2 && read(s[0],buf+3,2)==2 && !memcmp(buf,"endok",5) &&
            send(s[0],"x",1,MSG_NOSIGNAL)==-1 && errno==EPIPE;'''+end
    yield 'shutdown','read shutdown rejects peer writes',start+'''
        ok=!shutdown(s[1],SHUT_RD) && !shutdown(s[1],SHUT_RD) && !recv(s[1],buf,1,0) &&
            send(s[0],"x",1,MSG_NOSIGNAL)==-1 && errno==EPIPE && write(s[1],"b",1)==1 && read(s[0],buf,1)==1 && buf[0]=='b';'''+end
    yield 'shutdown','both directions share state across aliases',start+'''
        int alias=dup(s[0]);ok=alias>=0 && !shutdown(alias,SHUT_RDWR) && !close(alias) &&
            !recv(s[1],buf,1,0) && send(s[0],"x",1,MSG_NOSIGNAL)==-1 && errno==EPIPE;'''+end
    yield 'shutdown','invalid direction',start+'''ok=shutdown(s[0],3)==-1 && errno==EINVAL;'''+end
    yield 'send','last peer close reports EPIPE without SIGPIPE',start+'''
        int alias=dup(s[1]);ok=alias>=0 && !close(s[1]) && send(s[0],"a",1,0)==1 &&
            recv(alias,buf,1,0)==1 && !close(alias) && send(s[0],"a",1,MSG_NOSIGNAL)==-1 &&
            errno==EPIPE && !recv(s[0],buf,1,0) && !close(s[0]);'''
    yield 'recv','per-call nonblocking flag leaves descriptor flags unchanged',start.replace('|SOCK_NONBLOCK','')+'''
        ok=recv(s[0],buf,1,MSG_DONTWAIT)==-1 && errno==EAGAIN && !(fcntl(s[0],F_GETFL)&O_NONBLOCK);'''+end
    yield '__sendto_chk','binary payload exactly fills source',start+'''
        ok=__sendto_chk(s[1],"a\\0b",3,3,0,NULL,0)==3 && read(s[0],buf,5)==3 && !memcmp(buf,"a\\0b",3);'''+end
    yield '__recvfrom_chk','bounded receive preserves suffix',start+'''
        ok=write(s[0],"four",4)==4 && __recvfrom_chk(s[1],buf,3,3,0,NULL,NULL)==3 &&
            read(s[1],buf+3,2)==1 && !memcmp(buf,"four",4);'''+end
    for opt,expected in [('SO_TYPE','SOCK_STREAM'),('SO_DOMAIN','AF_UNIX'),('SO_PROTOCOL','0'),('SO_ERROR','0'),('SO_ACCEPTCONN','0')]:
        yield 'getsockopt',opt,start+f'''
            ok=!getsockopt(s[0],SOL_SOCKET,{opt},&val,&len) && len==sizeof val && val=={expected};'''+end
    for opt in ('SO_KEEPALIVE','SO_REUSEADDR','SO_BROADCAST'):
        yield 'setsockopt',opt+' on one endpoint only',start+f'''
            int one=1;ok=!setsockopt(s[0],SOL_SOCKET,{opt},&one,sizeof one) &&
                !getsockopt(s[0],SOL_SOCKET,{opt},&val,&len) && val==1 &&
                !getsockopt(s[1],SOL_SOCKET,{opt},&val,&len) && val==0;'''+end
    yield 'setsockopt','short integer rejected',start+'''
        ok=setsockopt(s[0],SOL_SOCKET,SO_REUSEADDR,&val,1)==-1 && errno==EINVAL;'''+end
    yield 'getsockopt','unsupported option',start+'''
        ok=getsockopt(s[0],SOL_SOCKET,9999,&val,&len)==-1 && errno==ENOPROTOOPT;'''+end
    for name,expr in [('send','send(fd,"x",1,0)'),('recv','recv(fd,buf,1,0)'),
                      ('sendto','sendto(fd,"x",1,0,NULL,0)'),('recvfrom','recvfrom(fd,buf,1,0,NULL,NULL)'),
                      ('shutdown','shutdown(fd,SHUT_RDWR)'),('getsockname','getsockname(fd,&a,&n)'),
                      ('getpeername','getpeername(fd,&a,&n)'),('getsockopt','getsockopt(fd,SOL_SOCKET,SO_TYPE,&a,&n)'),
                      ('setsockopt','setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&a,n)')]:
        yield name,'pipe is not a socket',f'''int p[2];if(pipe(p))return 13;int fd=p[0];char buf[2];
            struct sockaddr a;socklen_t n=sizeof a;errno=0;ok={expr}==-1 && errno==ENOTSOCK && !close(p[0]) && !close(p[1]);'''
    vectors='''struct iovec parts[3]={{(void *)"abc",3},{NULL,0},{(void *)"de",2}};
        struct msghdr m={0};m.msg_iov=parts;m.msg_iovlen=3;'''
    for kind in ('SOCK_STREAM','SOCK_DGRAM','SOCK_SEQPACKET'):
        setup=start.replace('SOCK_STREAM',kind)
        yield 'sendmsg',kind+' multiple vectors yield one message',setup+vectors+'''
            ok=sendmsg(s[0],&m,0)==5 && recv(s[1],buf,8,0)==5 && !memcmp(buf,"abcde",5);'''+end
        yield 'recvmsg',kind+' two nonadjacent buffers',setup+vectors+'''
            parts[0].iov_base=buf;parts[2].iov_base=buf+4;
            ok=write(s[0],"abcde",5)==5 && recvmsg(s[1],&m,0)==5 && !m.msg_flags &&
                !m.msg_namelen && !m.msg_controllen && !memcmp(buf,"abc\\0de",6);'''+end
        if kind=='SOCK_STREAM':continue
        yield 'recvmsg',kind+' report truncation in flags',setup+vectors+'''
            parts[0].iov_base=buf;parts[2].iov_base=buf+3;
            ok=write(s[0],"abcdefg",7)==7 && recvmsg(s[1],&m,MSG_PEEK)==5 && m.msg_flags==MSG_TRUNC &&
                recvmsg(s[1],&m,MSG_TRUNC)==7 && m.msg_flags==MSG_TRUNC && !memcmp(buf,"abcde",5);'''+end
        yield 'sendmsg',kind+' writev preserves packet boundary',setup+vectors+'''
            ok=writev(s[0],parts,3)==5 && sendmsg(s[0],&m,0)==5 && recv(s[1],buf,10,0)==5 &&
                recv(s[1],buf+5,10,0)==5 && !memcmp(buf,"abcdeabcde",10);'''+end
        yield 'recvmsg',kind+' readv does not discard vector suffix',setup+vectors+'''
            parts[0].iov_base=buf;parts[2].iov_base=buf+3;
            ok=write(s[0],"abcde",5)==5 && write(s[0],"fg",2)==2 && readv(s[1],parts,3)==5 &&
                !memcmp(buf,"abcde",5) && recvmsg(s[1],&m,0)==2 && !memcmp(buf,"fgcde",5);'''+end
    batch='''struct mmsghdr msgs[3]={0};struct iovec v[3]={{buf,4},{buf+4,4},{buf+8,4}};
        for(int i=0;i<3;i++){msgs[i].msg_hdr.msg_iov=&v[i];msgs[i].msg_hdr.msg_iovlen=1;}'''
    setup=start.replace('SOCK_STREAM','SOCK_DGRAM')+batch
    yield 'sendmmsg','separate packet lengths and order',setup+'''
        memcpy(buf,"firstwo!",8);v[0].iov_len=3;
        ok=sendmmsg(s[0],msgs,2,0)==2 && msgs[0].msg_len==3 && msgs[1].msg_len==4 &&
            read(s[1],buf+9,10)==3 && read(s[1],buf+12,10)==4 && !memcmp(buf+9,"firtwo!",7);'''+end
    yield 'recvmmsg','short batch and truncated message',setup+'''
        ok=write(s[0],"hello",5)==5 && write(s[0],"two",3)==3 && recvmmsg(s[1],msgs,3,MSG_DONTWAIT,NULL)==2 &&
            msgs[0].msg_len==4 && msgs[0].msg_hdr.msg_flags==MSG_TRUNC && msgs[1].msg_len==3 &&
            !msgs[1].msg_hdr.msg_flags && !msgs[2].msg_len && !memcmp(buf,"helltwo",7);'''+end
    yield 'recvmmsg','nonblocking empty batch',setup+'''
        ok=recvmmsg(s[1],msgs,3,MSG_DONTWAIT,NULL)==-1 && errno==EAGAIN;'''+end
    yield 'sendmmsg','empty batch',setup+'''ok=!sendmmsg(s[0],msgs,0,0);'''+end
    for name in ('sendmsg','recvmsg'):
        yield name,'too many vectors',start+vectors+f'''
            m.msg_iovlen=1025;ok={name}(s[1],&m,0)==-1 && errno==EMSGSIZE;'''+end
    control='''union {struct cmsghdr align; unsigned char data[CMSG_SPACE(3)+CMSG_SPACE(5)];} u;
        struct msghdr m={0};m.msg_control=u.data;m.msg_controllen=sizeof u.data;
        struct cmsghdr *first=CMSG_FIRSTHDR(&m),*second=(struct cmsghdr *)(u.data+CMSG_SPACE(3));
        first->cmsg_len=CMSG_LEN(3);second->cmsg_len=CMSG_LEN(5);'''
    yield '__cmsg_nxthdr','aligned next header and end of list',control+'''
        ok=__cmsg_nxthdr(&m,first)==second && !CMSG_NXTHDR(&m,second) &&
            CMSG_DATA(first)+3==(unsigned char *)first+CMSG_LEN(3);'''
    yield '__cmsg_nxthdr','insufficient room for second header',control+'''
        m.msg_controllen=CMSG_SPACE(3)+sizeof(struct cmsghdr)-1;ok=!__cmsg_nxthdr(&m,first);'''
    yield '__cmsg_nxthdr','short initial header',control+'''
        first->cmsg_len=sizeof(*first)-1;ok=__cmsg_nxthdr(&m,first)==first+1;'''
