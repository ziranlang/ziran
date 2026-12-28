"""System V semaphore control postconditions for isolated sets."""


def declarations():
    yield '#include <sys/sem.h>'
    yield '#include <unistd.h>'
    yield '#include <sched.h>'
    yield '''
static int set_value(int id, int index, int n) {
    union semun arg = {0}; arg.val = n;
    return semctl(id, index, SETVAL, arg);
}
static int transfer(int id, int cmd, unsigned short *values) {
    union semun arg = {0}; arg.array = values;
    return semctl(id, 0, cmd, arg);
}
static int inspect(int id, struct semid_ds *info) {
    union semun arg = {0}; arg.buf = info;
    return semctl(id, 0, IPC_STAT, arg);
}'''


START = '''
    int id = semget(IPC_PRIVATE, 3, 0600);
    if (id < 0) return 81;
    union semun arg = {0};
    errno = 71;'''


def checks():
    for op in ('GETVAL', 'GETPID', 'GETNCNT', 'GETZCNT'):
        yield 'semctl', f'new set {op}', START + f'''
            ok = !semctl(id, 2, {op}, arg) && errno == 71;'''
    for n in (0, 1, 255, 256, 32767):
        yield 'semctl', f'set and read {n} at middle index', START + f'''
            ok = !set_value(id, 1, {n}) && semctl(id, 1, GETVAL, arg) == {n} &&
                 semctl(id, 1, GETPID, arg) == getpid() && !semctl(id, 0, GETVAL, arg) &&
                 !semctl(id, 2, GETVAL, arg);'''
    for n in (-1, 32768):
        yield 'semctl', f'reject out-of-range {n} without changing the value', START + f'''
            ok = !set_value(id, 0, 11) && set_value(id, 0, {n}) == -1 && errno == ERANGE &&
                 semctl(id, 0, GETVAL, arg) == 11;'''
    yield 'semctl', 'read all initial values with canaries', START + '''
        unsigned short out[] = {13, 17, 19, 23, 29};
        ok = !transfer(id, GETALL, out + 1) && out[0] == 13 && !out[1] && !out[2] && !out[3] && out[4] == 29;'''
    yield 'semctl', 'copy all values and record caller on every index', START + '''
        unsigned short in[] = {11, 32767, 0}, out[] = {0, 0, 7};
        ok = !transfer(id, SETALL, in);
        in[0] = 5;
        ok = ok && !transfer(id, GETALL, out) && out[0] == 11 && out[1] == 32767 && !out[2] &&
             semctl(id, 0, GETPID, arg) == getpid() && semctl(id, 2, GETPID, arg) == getpid();'''
    for index in range(3):
        yield 'semctl', f'invalid element {index} rolls back SETALL', START + f'''
            unsigned short in[] = {{1, 2, 3}}, out[] = {{0, 0, 0}};
            in[{index}] = 32768;
            ok = !set_value(id, 1, 42) && transfer(id, SETALL, in) == -1 && errno == ERANGE &&
                 !transfer(id, GETALL, out) && !out[0] && out[1] == 42 && !out[2];'''
    yield 'semctl', 'metadata before and after semop', START + '''
        struct semid_ds info;
        struct sembuf op = {2, 7, IPC_NOWAIT};
        ok = !inspect(id, &info) && info.sem_nsems == 3 && info.sem_perm.mode == 0600 &&
             info.sem_ctime > 0 && !info.sem_otime && !semop(id, &op, 1) &&
             !inspect(id, &info) && info.sem_otime > 0 && semctl(id, 2, GETVAL, arg) == 7;'''
    yield 'semctl', 'IPC_RMID invalidates the handle and releases the key', '''
        int id = semget(741, 1, IPC_CREAT | IPC_EXCL | 0600);
        union semun arg = {0};
        ok = id >= 0 && !semctl(id, 0, IPC_RMID, arg) && semctl(id, 0, GETVAL, arg) == -1 &&
             errno == EINVAL && semget(741, 0, 0) == -1 && errno == ENOENT;
        int next = semget(741, 1, IPC_CREAT | IPC_EXCL | 0600);
        ok = ok && next >= 0 && next != id && !semctl(next, 0, GETVAL, arg);'''
    for index in (-1, 3):
        yield 'semctl', f'invalid index {index}', START + f'''
            ok = semctl(id, {index}, GETVAL, arg) == -1 && errno == EINVAL;'''
    yield 'semctl', 'negative set identifier', START + '''
        ok = semctl(-1, 0, GETVAL, arg) == -1 && errno == EINVAL;'''
    yield 'semctl', 'unknown command', START + '''
        ok = semctl(id, 0, 9999, arg) == -1 && errno == EINVAL;'''
