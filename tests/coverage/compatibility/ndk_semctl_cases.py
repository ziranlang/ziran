"""System V semaphore control postconditions for isolated sets."""

import ndk_mapped_ipc


def declarations():
    yield '#include <sys/sem.h>'
    yield '#include <unistd.h>'
    yield '#include <sched.h>'
    yield ndk_mapped_ipc.MAP_IDS
    yield '''
static int set_value(int id, int index, int n) {
    union semun arg = {0}; arg.val = n;
    return semctl(id, index, SETVAL, arg);
}
static int transfer(int id, int cmd, unsigned short *values) {
    union semun arg = {0}; arg.array = values;
    return semctl(id, 0, cmd, arg);
}
static int set_mode(int id, int mode) {
    struct semid_ds info = {0};
    union semun arg = {0}; arg.buf = &info;
    info.sem_perm.uid = geteuid();
    info.sem_perm.gid = getegid();
    info.sem_perm.mode = mode;
    info.sem_nsems = 17;
    info.sem_otime = 9;
    return semctl(id, 0, IPC_SET, arg);
}
static int fill_undo(int id) {
    struct sembuf ops[] = {{0, SEMVMX, SEM_UNDO}, {0, -SEMVMX, IPC_NOWAIT},
                           {1, SEMVMX, SEM_UNDO}, {1, -SEMVMX, IPC_NOWAIT}};
    return semop(id, ops, 4);
}
static int extend_undo(int id, int index) {
    struct sembuf op = {index, 2, SEM_UNDO | IPC_NOWAIT};
    return semop(id, &op, 1);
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
    yield 'semctl', 'IPC_SET changes mode but not size, values or operation time', START + '''
        struct semid_ds info;
        ok = !set_value(id, 1, 7) && !set_mode(id, 0640) && !inspect(id, &info) &&
             info.sem_perm.mode == 0640 && info.sem_perm.uid == geteuid() &&
             info.sem_perm.gid == getegid() && info.sem_perm.cuid == geteuid() &&
             info.sem_perm.cgid == getegid() && info.sem_nsems == 3 && !info.sem_otime &&
             semctl(id, 1, GETVAL, arg) == 7 && errno == 71;'''
    yield 'semctl', 'read-only denies scalar, vector and semop writes', START + '''
        unsigned short values[] = {7, 8, 9};
        struct sembuf change = {1, 1, IPC_NOWAIT};
        ok = !set_value(id, 1, 13) && !set_mode(id, 0400) &&
             set_value(id, 1, 12) == -1 && errno == EACCES &&
             transfer(id, SETALL, values) == -1 && errno == EACCES &&
             semop(id, &change, 1) == -1 && errno == EACCES &&
             semctl(id, 1, GETVAL, arg) == 13;'''
    yield 'semctl', 'alter-only denies reads and permits writes until owner restores mode', START + '''
        unsigned short values[] = {7, 8, 9};
        struct semid_ds info;
        ok = !set_mode(id, 0200) && !set_value(id, 2, 9) &&
             inspect(id, &info) == -1 && errno == EACCES &&
             semctl(id, 2, GETVAL, arg) == -1 && errno == EACCES &&
             transfer(id, GETALL, values) == -1 && errno == EACCES && values[0] == 7 &&
             !set_mode(id, 0600) && semctl(id, 2, GETVAL, arg) == 9;'''
    yield 'semctl', 'SETVAL clears undo only at the selected index', START + '''
        ok = !fill_undo(id) && !set_value(id, 0, 0) && !extend_undo(id, 0) &&
             extend_undo(id, 1) == -1 && errno == ERANGE &&
             semctl(id, 0, GETVAL, arg) == 2 && !semctl(id, 1, GETVAL, arg);'''
    yield 'semctl', 'SETALL clears undo on every index', START + '''
        unsigned short values[] = {1, 2, 3};
        ok = !fill_undo(id) && !transfer(id, SETALL, values) &&
             !extend_undo(id, 0) && !extend_undo(id, 1) &&
             semctl(id, 0, GETVAL, arg) == 3 && semctl(id, 1, GETVAL, arg) == 4;'''
    yield 'semctl', 'rejected SETALL preserves prior undo adjustments', START + '''
        unsigned short values[] = {1, 2, 32768};
        ok = !fill_undo(id) && transfer(id, SETALL, values) == -1 && errno == ERANGE &&
             extend_undo(id, 0) == -1 && errno == ERANGE &&
             extend_undo(id, 1) == -1 && errno == ERANGE &&
             !semctl(id, 0, GETVAL, arg) && !semctl(id, 1, GETVAL, arg);'''
    yield 'semctl', 'failed semop leaves prior PID and operation time unset', START + '''
        struct semid_ds info;
        struct sembuf ops[] = {{1, 1, 0}, {2, -1, IPC_NOWAIT}};
        ok = semop(id, ops, 2) == -1 && errno == EAGAIN &&
             !semctl(id, 1, GETPID, arg) && !inspect(id, &info) && !info.sem_otime &&
             !semop(id, ops, 1) && semctl(id, 1, GETPID, arg) == getpid() &&
             !semctl(id, 2, GETPID, arg) && !inspect(id, &info) && info.sem_otime > 0;'''
    for cmd in ('GETALL', 'SETALL', 'IPC_STAT', 'IPC_SET'):
        yield 'semctl', f'{cmd} rejects null data', START + f'''
            arg.array = NULL;
            ok = semctl(id, 0, {cmd}, arg) == -1 && errno == EFAULT;'''
    yield 'semctl', 'zero operation records the PID without changing the value', START + '''
        struct sembuf op = {1, 0, IPC_NOWAIT};
        ok = !semop(id, &op, 1) && semctl(id, 1, GETPID) == getpid() &&
             !semctl(id, 1, GETVAL) && !semctl(id, 0, GETPID) && errno == 71;'''
    yield 'semctl', 'removing the middle set preserves adjacent sets', START + '''
        int b = semget(IPC_PRIVATE, 1, 0600), c = semget(IPC_PRIVATE, 1, 0600);
        ok = b >= 0 && c >= 0 && !set_value(id, 0, 23) && !set_value(c, 0, 47) &&
             !semctl(b, 0, IPC_RMID) && semctl(b, 0, GETVAL) == -1 && errno == EINVAL &&
             semctl(id, 0, GETVAL) == 23 && semctl(c, 0, GETVAL) == 47;'''
    yield 'semctl', 'owner may remove a set without read or write access', START + '''
        ok = !set_mode(id, 0) && !semctl(id, 0, IPC_RMID) &&
             semctl(id, 0, GETVAL) == -1 && errno == EINVAL;'''
