"""Exercise only queues created by this process. Never wait for another process."""


def declarations():
    yield '#include <sys/msg.h>'
    yield '#include <unistd.h>'
    yield '#include <sched.h>'
    yield '#include <limits.h>'
    yield '''
struct packet { long type; unsigned char data[12]; };
static int put(int q,long type,int tag,int count) {
    struct packet p={type,{0}};
    p.data[0]=(unsigned char)tag;
    p.data[2]=0xff;
    return msgsnd(q,&p,count,IPC_NOWAIT);
}
static int take(int q,long selector,int flags,long type,int tag) {
    struct packet p={0,{0}};
    memset(p.data,0xa5,sizeof p.data);
    return msgrcv(q,&p,sizeof p.data,selector,IPC_NOWAIT|flags)==3 && p.type==type &&
           p.data[0]==tag && !p.data[1] && p.data[2]==0xff && p.data[3]==0xa5;
}'''


# Each launch gets its own IPC namespace. Queue teardown is
# automatic even on IA32, where the pinned msgctl wrapper rejects IPC_RMID.
START = '''
    int q=msgget(IPC_PRIVATE,0600);
    if(q<0)return 81;
    struct packet out={-32,{77,78,79}};
    errno=57;'''
FILL = '''
    if(put(q,7,11,3) || put(q,2,22,3) || put(q,4,33,3) || put(q,2,44,3))return 83;'''


def checks():
    for mode in ('0600', '0640', '0660', 'IPC_CREAT|IPC_EXCL|0600'):
        yield 'msgget', 'independent private queue ' + mode, START + f'''
            int other=msgget(IPC_PRIVATE,{mode});
            ok=other>=0 && other!=q && errno==57 && !put(q,5,1,3) && !put(other,5,2,3) &&
               take(other,0,0,5,2) && take(q,0,0,5,1);'''
    yield 'msgget', 'exclusive creation and lookup of a key', '''
        key_t key=0x554433;
        int q=msgget(key,IPC_CREAT|IPC_EXCL|0600);
        if(q<0)return 86;
        ok=msgget(key,0)==q && msgget(key,IPC_CREAT|0600)==q &&
           msgget(key,IPC_CREAT|IPC_EXCL|0600)==-1 && errno==EEXIST &&
           !put(q,8,42,3) && take(msgget(key,0),8,0,8,42);'''
    yield 'msgget', 'lookup without creation', '''
        ok=msgget(0x554434,0)==-1 && errno==ENOENT;'''
    for typ in (0, -1, -2147):
        yield 'msgsnd', f'invalid type {typ}', START + f'''
            ok=put(q,{typ},8,3)==-1 && errno==EINVAL && msgrcv(q,&out,12,0,IPC_NOWAIT)==-1 && errno==ENOMSG;'''
    for length in (0, 1, 2, 3, 12):
        yield 'msgsnd', f'copy {length} payload bytes before return', START + f'''
            struct packet in={{12,{{1,0,255,4,5,6,7,8,9,10,11,12}}}};
            struct packet expected=in;
            int rc=msgsnd(q,&in,{length},IPC_NOWAIT);
            memset(&in,0,sizeof in);memset(out.data,0xa5,sizeof out.data);
            ok=!rc && errno==57 && msgrcv(q,&out,12,0,IPC_NOWAIT)=={length} && out.type==12 &&
               !memcmp(expected.data,out.data,{length}) && msgrcv(q,&out,12,0,IPC_NOWAIT)==-1 && errno==ENOMSG;'''
    for selector, flags, typ, tag in [(0, '0', 7, 11), (2, '0', 2, 22), (4, '0', 4, 33),
                                       (-7, '0', 2, 22), (-3, '0', 2, 22), (-2, '0', 2, 22),
                                       (7, 'MSG_EXCEPT', 2, 22), (2, 'MSG_EXCEPT', 7, 11)]:
        yield 'msgrcv', f'select {selector} with {flags}', START + FILL + f'''
            ok=take(q,{selector},{flags},{typ},{tag}) && errno==57 &&
               take(q,0,0,{2 if typ == 7 else 7},{22 if typ == 7 else 11});'''
    yield 'msgrcv', 'remove middle, head and tail in order', START + FILL + '''
        ok=take(q,4,0,4,33) && take(q,2,0,2,22) && take(q,2,0,2,44) && take(q,0,0,7,11) &&
           msgrcv(q,&out,12,0,IPC_NOWAIT)==-1 && errno==ENOMSG && out.type==-32 && out.data[0]==77;'''
    for selector in (-1, 1, 8):
        yield 'msgrcv', f'missing type {selector} leaves queue intact', START + FILL + f'''
            ok=msgrcv(q,&out,12,{selector},IPC_NOWAIT)==-1 && errno==ENOMSG && out.type==-32 &&
               take(q,0,0,7,11) && take(q,0,0,2,22) && take(q,0,0,4,33) && take(q,0,0,2,44);'''
    yield 'msgrcv', 'short buffer leaves message for truncating read', START + FILL + '''
        ok=msgrcv(q,&out,1,4,IPC_NOWAIT)==-1 && errno==E2BIG && out.type==-32 && out.data[0]==77 &&
           msgrcv(q,&out,1,4,IPC_NOWAIT|MSG_NOERROR)==1 && out.type==4 && out.data[0]==33 &&
           out.data[1]==78 && msgrcv(q,&out,12,4,IPC_NOWAIT)==-1 && errno==ENOMSG;'''
    for name, call in [('msgsnd', 'put(-1,3,42,3)'),
                       ('msgrcv', 'msgrcv(-1,&out,12,0,IPC_NOWAIT)')]:
        yield name, 'invalid queue ID', START + f'''
            ok={call}==-1 && errno==EINVAL && out.type==-32;'''
    yield 'msgsnd', 'nonblocking byte limit and refill', START + '''
        struct large { long type; unsigned char data[MSGMAX]; } large;
        large.type=123;memset(large.data,0x34,sizeof large.data);
        ok=!msgsnd(q,&large,MSGMAX,IPC_NOWAIT) && !msgsnd(q,&large,MSGMAX,IPC_NOWAIT) &&
           put(q,1,0,1)==-1 && errno==EAGAIN &&
           msgrcv(q,&large,MSGMAX,0,IPC_NOWAIT)==MSGMAX && large.type==123 &&
           large.data[0]==0x34 && large.data[MSGMAX-1]==0x34 && !put(q,5,1,3) && take(q,5,0,5,1);'''
    yield 'msgsnd', 'oversized message is rejected', START + '''
        struct large { long type; unsigned char data[MSGMAX+1]; } large;
        large.type=1;memset(large.data,0,sizeof large.data);
        ok=msgsnd(q,&large,sizeof large.data,IPC_NOWAIT)==-1 && errno==EINVAL &&
           msgrcv(q,&out,12,0,IPC_NOWAIT)==-1 && errno==ENOMSG;'''
    yield 'msgrcv', 'zero-length truncation consumes just the matching message', START + FILL + '''
        ok=!msgrcv(q,&out,0,2,IPC_NOWAIT|MSG_NOERROR) && out.type==2 && out.data[0]==77 &&
           take(q,2,0,2,44) && take(q,0,0,7,11);'''
    for index, typ, tag in [(0, 7, 11), (1, 2, 22), (3, 2, 44)]:
        yield 'msgrcv', f'peek at queue position {index} without consuming', START + FILL + f'''
            ok=take(q,{index},MSG_COPY,{typ},{tag}) && take(q,0,0,7,11) && take(q,0,0,2,22) &&
               take(q,0,0,4,33) && take(q,0,0,2,44);'''
    yield 'msgrcv', 'copy requires nonblocking mode and excludes MSG_EXCEPT', START + FILL + '''
        ok=msgrcv(q,&out,12,0,MSG_COPY)==-1 && errno==EINVAL &&
           msgrcv(q,&out,12,0,IPC_NOWAIT|MSG_COPY|MSG_EXCEPT)==-1 && errno==EINVAL &&
           msgrcv(q,&out,12,4,IPC_NOWAIT|MSG_COPY)==-1 && errno==ENOMSG &&
           out.type==-32 && take(q,0,0,7,11);'''
    yield 'msgrcv', 'most negative selector takes the earliest lowest type', START + FILL + '''
        ok=take(q,LONG_MIN,0,2,22) && take(q,LONG_MIN,0,2,44) && take(q,LONG_MIN,0,4,33);'''
