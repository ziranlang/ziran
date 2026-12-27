"""Check atomic System V semaphore operations without relying on semctl."""


def declarations():
    yield '#include <sched.h>'
    yield '#include <time.h>'
    yield '#include <sys/sem.h>'
    yield '''
static int change(int id,unsigned short n,short amount) {
    struct sembuf op={n,amount,IPC_NOWAIT};
    return semop(id,&op,1);
}
/* Subtract, test for zero, and restore in one transaction. A failed test
 * rolls back the subtraction, so an incorrect value is observable too. */
static int exact(int id,unsigned short n,short value) {
    struct sembuf ops[3]={{n,-value,IPC_NOWAIT},{n,0,IPC_NOWAIT},{n,value,IPC_NOWAIT}};
    return !semop(id,ops,3);
}'''


START = '''
    int id=semget(IPC_PRIVATE,3,0600);
    if(id<0)return 90;
    struct timespec zero={0,0};
    errno=71;'''


def checks():
    for count in (1, 2, 16, 128):
        yield 'semget', f'separate private sets of size {count}', START + f'''
            int other=semget(IPC_PRIVATE,{count},IPC_CREAT|IPC_EXCL|0600);
            ok=other>=0 && other!=id && errno==71 && exact(other,{count-1},0) &&
               !change(other,0,5) && exact(other,0,5) && exact(id,0,0) &&
               change(other,{count},1)==-1 && errno==EFBIG;'''
    for count in (-1, 0, 'SEMMSL+1'):
        yield 'semget', f'invalid new size {count}', f'''
            ok=semget(IPC_PRIVATE,{count},0600)==-1 && errno==EINVAL;'''
    yield 'semget', 'named lookup reuses the original set and size', '''
        key_t key=0x3355;
        int id=semget(key,4,IPC_CREAT|IPC_EXCL|0600);
        if(id<0)return 91;
        ok=!change(id,3,9) && semget(key,0,0)==id && semget(key,3,IPC_CREAT|0600)==id &&
           semget(key,5,0)==-1 && errno==EINVAL && semget(key,4,IPC_CREAT|IPC_EXCL|0600)==-1 &&
           errno==EEXIST && semget(key+1,1,0)==-1 && errno==ENOENT && exact(semget(key,1,0),3,9);'''
    for name in ('semop', 'semtimedop'):
        def call(ops='ops', count=1, queue='id', timeout='&zero'):
            tail = ',' + timeout if name == 'semtimedop' else ''
            return f'{name}({queue},{ops},{count}{tail})'

        for value in (1, 5, 256, 'SEMVMX'):
            yield name, f'exact increment, decrement and zero wait {value}', START + f'''
                struct sembuf ops[2]={{{{1,{value},IPC_NOWAIT}},{{1,0,IPC_NOWAIT}}}};
                ok=!{call()} && errno==71 && exact(id,1,{value});
                ops[0].sem_op=-({value});
                ok=ok && !{call(count=2)} && exact(id,1,0);'''
        yield name, 'atomic changes with repeated indices', START + f'''
            struct sembuf ops[6]={{{{0,8,0}},{{1,3,0}},{{0,-6,IPC_NOWAIT}},{{2,0,IPC_NOWAIT}},
                                   {{1,-3,IPC_NOWAIT}},{{1,0,IPC_NOWAIT}}}};
            ok=!{call(count=6)} && errno==71 && exact(id,0,2) && exact(id,1,0) && exact(id,2,0);'''
        for final, error in [('1,-2', 'EAGAIN'), ('0,0', 'EAGAIN'), ('3,1', 'EFBIG'),
                             ('0,SEMVMX', 'ERANGE')]:
            yield name, 'rollback after ' + final, START + f'''
                struct sembuf ops[3]={{{{0,2,0}},{{1,1,0}},{{{final},IPC_NOWAIT}}}};
                ok={call(count=3)}==-1 && errno=={error} && exact(id,0,0) && exact(id,1,0);'''
        yield name, 'limit on batch size and empty batch', START + f'''
            struct sembuf ops[SEMOPM+1];memset(ops,0,sizeof ops);
            ok=!{call(count='SEMOPM')} && {call(count='SEMOPM+1')}==-1 && errno==E2BIG &&
               {call(count=0)}==-1 && errno==EINVAL && exact(id,0,0);'''
        yield name, 'negative set ID', START + f'''
            struct sembuf ops[1]={{{{0,1,0}}}};
            ok={call(queue=-1)}==-1 && errno==EINVAL && exact(id,0,0);'''
        yield name, 'undo bookkeeping is invisible during the transaction', START + f'''
            struct sembuf ops[2]={{{{0,5,SEM_UNDO}},{{0,-2,SEM_UNDO|IPC_NOWAIT}}}};
            ok=!{call(count=2)} && exact(id,0,3);'''
    for seconds, nanos in [(-1, 0), (0, -1), (0, 1000000000)]:
        yield 'semtimedop', f'invalid timeout {seconds} s {nanos} ns', START + f'''
            struct timespec invalid={{{seconds},{nanos}}};struct sembuf op={{0,2,0}};
            ok=semtimedop(id,&op,1,&invalid)==-1 && errno==EINVAL && exact(id,0,0);'''
    yield 'semtimedop', 'zero timeout on wait and successful untimed operation', START + '''
        struct sembuf op={1,-1,0};
        ok=semtimedop(id,&op,1,&zero)==-1 && errno==EAGAIN && !change(id,1,1) &&
           !semtimedop(id,&op,1,NULL) && exact(id,1,0);'''
    yield 'semtimedop', 'relative timeout expires without consuming earlier increments', START + '''
        struct timespec wait={0,1000000}, start, end;
        struct sembuf ops[2]={{0,2,0},{1,-1,0}};
        ok=!clock_gettime(CLOCK_MONOTONIC,&start) && semtimedop(id,ops,2,&wait)==-1 &&
           errno==EAGAIN && !clock_gettime(CLOCK_MONOTONIC,&end) &&
           (end.tv_sec-start.tv_sec)*1000000000LL+end.tv_nsec-start.tv_nsec>=1000000 &&
           !wait.tv_sec && wait.tv_nsec==1000000 && exact(id,0,0) && exact(id,1,0);'''
    for name in ('semop', 'semtimedop'):
        args = 'id,ops,3' + (',&zero' if name == 'semtimedop' else '')
        yield name, 'undo adjustment overflow rolls back the entire batch', START + f'''
            struct sembuf ops[3]={{{{0,SEMVMX,SEM_UNDO}},{{0,-SEMVMX,0}},{{0,2,SEM_UNDO}}}};
            ok={name}({args})==-1 && errno==ERANGE && exact(id,0,0);
            ops[2].sem_op=1;
            ok=ok && !{name}({args}) && exact(id,0,1);'''
