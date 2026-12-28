"""System V segment creation, aliasing, detach and removal in a private namespace."""

import ndk_mapped_ipc


def declarations():
    yield '#include <stdint.h>'
    yield '#include <sched.h>'
    yield '#include <sys/shm.h>'
    yield '#include <unistd.h>'
    yield ndk_mapped_ipc.MAP_IDS
    yield '''static unsigned char *attach(int id, int flags) {
    void *p = shmat(id, NULL, flags);
    if (p == (void *)-1) exit(82);
    return p;
}
static int zeroed(const unsigned char *p, size_t size) {
    for (size_t i = 0; i < size; i++) {
        if (p[i]) return 0;
    }
    return 1;
}'''


START = '''
    int id = shmget(IPC_PRIVATE, 257, 0600);
    if (id < 0) return 81;
    errno = 71;'''


def checks():
    yield 'shmget', 'zero size cannot create a segment', '''
        ok = shmget(IPC_PRIVATE, 0, 0600) == -1 && errno == EINVAL;'''
    yield 'shmget', 'missing key without creation', '''
        ok = shmget(712, 1, 0600) == -1 && errno == ENOENT;'''
    yield 'shmget', 'exclusive creation rejects duplicate and preserves contents', '''
        int id = shmget(713, 8, IPC_CREAT | IPC_EXCL | 0600);
        unsigned char *p = attach(id, 0);
        p[7] = 165;
        ok = shmget(713, 8, IPC_CREAT | IPC_EXCL | 0600) == -1 && errno == EEXIST &&
             shmget(713, 8, 0) == id && p[7] == 165 && !shmdt(p);'''
    for size in (0, 1, 127, 128, 129):
        match = '== -1 && errno == EINVAL' if size > 128 else '== id && errno == 71'
        yield 'shmget', f'lookup of 128 bytes requesting {size}', f'''
            key_t key = {1024 + size};
            int id = shmget(key, 128, IPC_CREAT | IPC_EXCL | 0600);
            errno = 71;
            ok = id >= 0 && shmget(key, {size}, IPC_CREAT | 0600) {match} &&
                 shmget(key, 128, 0) == id;'''
    yield 'shmget', 'private allocations do not share data', START + '''
        int other = shmget(IPC_PRIVATE, 257, IPC_CREAT | IPC_EXCL | 0600);
        unsigned char *a = attach(id, 0), *b = attach(other, 0);
        a[0] = 31;
        b[256] = 77;
        ok = other != id && !b[0] && !a[256] && a[0] == 31 && b[256] == 77 &&
             !shmdt(b) && !shmdt(a);'''

    for size in (1, 17, 4095, 4096, 4097, 8193):
        yield 'shmat', f'initial zero fill and persistence over {size} bytes', f'''
            int id = shmget(IPC_PRIVATE, {size}, 0600);
            unsigned char *p = attach(id, 0);
            ok = zeroed(p, {size});
            for (int i = 0; i < {size}; i++) p[i] = (unsigned char)(i * 17 + 9);
            if (shmdt(p)) return 83;
            const unsigned char *q = attach(id, SHM_RDONLY);
            for (int i = 0; i < {size}; i++) ok = ok && q[i] == (unsigned char)(i * 17 + 9);
            ok = ok && !shmdt(q);'''
    yield 'shmat', 'two live writable mappings observe each other immediately', START + '''
        unsigned char *a = attach(id, 0), *b = attach(id, 0);
        a[0] = 11;
        b[256] = 22;
        ok = a != b && b[0] == 11 && a[256] == 22 && errno == 71 && !shmdt(b) && !shmdt(a);'''
    yield 'shmat', 'live read-only view observes overwritten bytes', START + '''
        unsigned char *p = attach(id, 0);
        const unsigned char *q = attach(id, SHM_RDONLY);
        p[13] = 71;
        ok = p != q && q[13] == 71;
        p[13] = 173;
        ok = ok && q[13] == 173 && !shmdt(q) && !shmdt(p);'''
    for flag in ('0', 'SHM_RDONLY'):
        yield 'shmat', f'invalid segment with flags {flag}', f'''
            ok = shmat(-1, NULL, {flag}) == (void *)-1 && errno == EINVAL;'''

    for offset in (1, 13, 256):
        yield 'shmdt', f'interior offset {offset} does not detach', START + f'''
            unsigned char *p = attach(id, 0);
            p[13] = 123;
            ok = shmdt(p + {offset}) == -1 && errno == EINVAL && p[13] == 123 && !shmdt(p);'''
    yield 'shmdt', 'second detach fails without affecting a sibling', START + '''
        unsigned char *a = attach(id, 0), *b = attach(id, 0);
        a[12] = 47;
        ok = !shmdt(a) && errno == 71 && shmdt(a) == -1 && errno == EINVAL &&
             b[12] == 47 && !shmdt(b);'''
    yield 'shmdt', 'detach out of order preserves remaining views', START + '''
        unsigned char *a = attach(id, 0), *b = attach(id, 0), *c = attach(id, 0);
        b[2] = 17;
        ok = !shmdt(b) && c[2] == 17;
        c[2] = 29;
        ok = ok && !shmdt(c) && a[2] == 29 && !shmdt(a);'''

    yield 'shmat', 'aligned views and bulk writes crossing a page boundary', """
        int id = shmget(IPC_PRIVATE, 8193, 0600);
        unsigned char *a = attach(id, 0), *b = attach(id, SHM_RDONLY);
        unsigned char bytes[] = {11, 0, 33, 44, 55};
        ok = (uintptr_t)a % SHMLBA == 0 && (uintptr_t)b % SHMLBA == 0 &&
             memcpy(a + 4094, bytes, sizeof bytes) == a + 4094 &&
             !memcmp(b + 4094, bytes, sizeof bytes) && !b[4093] && !b[4099] &&
             memset(a + 4095, 99, 3) == a + 4095 && b[4094] == 11 &&
             b[4095] == 99 && b[4097] == 99 && b[4098] == 55 && !shmdt(a) && !shmdt(b);"""
    yield 'shmat', 'aggregate assignment and strings share the same bytes', START + """
        struct record { int code; char text[16]; } value = {74, "shared"}, copy;
        struct record *a = (struct record *)attach(id, 0);
        struct record *b = (struct record *)attach(id, 0);
        *a = value;
        b->text[0] = 'S';
        copy = *b;
        ok = a != b && a->code == 74 && copy.code == 74 && strlen(b->text) == 6 &&
             !strcmp(a->text, "Shared") && !strcmp(copy.text, "Shared") && !shmdt(a) && !shmdt(b);"""
    yield 'shmat', 'read-only segment permits only read-only attachments', """
        int id = shmget(IPC_PRIVATE, 32, 0400);
        const unsigned char *p = attach(id, SHM_RDONLY);
        ok = shmat(id, NULL, 0) == (void *)-1 && errno == EACCES && zeroed(p, 32) && !shmdt(p);"""
    yield 'shmat', 'no write-only attachment even for the owner', """
        int id = shmget(IPC_PRIVATE, 32, 0200);
        ok = id >= 0 && shmat(id, NULL, 0) == (void *)-1 && errno == EACCES &&
             shmat(id, NULL, SHM_RDONLY) == (void *)-1 && errno == EACCES;"""
    yield 'shmat', 'remap requires a non-null address', START + """
        ok = shmat(id, NULL, SHM_REMAP) == (void *)-1 && errno == EINVAL;"""
    yield 'shmget', 'key lookup checks requested access', """
        int id = shmget(793, 32, IPC_CREAT | 0400);
        ok = id >= 0 && shmget(793, 0, 0200) == -1 && errno == EACCES && shmget(793, 0, 0400) == id;"""
    yield 'shmdt', 'unrelated address leaves attachment live', START + """
        unsigned char *p = attach(id, 0);
        p[19] = 63;
        ok = shmdt(&id) == -1 && errno == EINVAL && p[19] == 63 && !shmdt(p);"""

    yield 'shmctl', 'size, creator and initial metadata', START + '''
        struct shmid_ds st;
        ok = !shmctl(id, IPC_STAT, &st) && errno == 71 && st.shm_segsz == 257 &&
             st.shm_perm.mode == 0600 && st.shm_perm.uid == geteuid() && st.shm_perm.gid == getegid() &&
             st.shm_cpid == getpid() && !st.shm_lpid && !st.shm_nattch && st.shm_ctime > 0 &&
             !st.shm_atime && !st.shm_dtime;'''
    yield 'shmctl', 'attachment counts and process metadata', START + '''
        struct shmid_ds st;
        unsigned char *a = attach(id, 0), *b = attach(id, SHM_RDONLY);
        ok = !shmctl(id, IPC_STAT, &st) && st.shm_nattch == 2 && st.shm_lpid == getpid() &&
             st.shm_atime > 0 && !st.shm_dtime && !shmdt(a) && !shmctl(id, IPC_STAT, &st) &&
             st.shm_nattch == 1 && st.shm_dtime > 0 && !shmdt(b) &&
             !shmctl(id, IPC_STAT, &st) && !st.shm_nattch;'''
    for mode in ('0400', '0600', '0640', '0666', '0777'):
        yield 'shmctl', f'change mode to {mode} without resizing or losing data', START + f'''
            struct shmid_ds st;
            unsigned char *p = attach(id, 0);
            p[256] = 81;
            if (!shmctl(id, IPC_STAT, &st)) {{
                st.shm_perm.mode = {mode};
                st.shm_segsz = 3;
                st.shm_nattch = 5;
                ok = !shmctl(id, IPC_SET, &st) && !shmctl(id, IPC_STAT, &st) &&
                     st.shm_perm.mode == {mode} && st.shm_segsz == 257 && st.shm_nattch == 1 &&
                     p[256] == 81 && !shmdt(p);
            }}'''
    yield 'shmctl', 'unattached removal invalidates the identifier', START + '''
        struct shmid_ds st;
        ok = !shmctl(id, IPC_RMID, NULL) && errno == 71 && shmctl(id, IPC_STAT, &st) == -1 &&
             errno == EINVAL && shmat(id, NULL, 0) == (void *)-1 && errno == EINVAL;'''
    yield 'shmctl', 'reuse key before last detach keeps old bytes isolated', '''
        int id = shmget(951, 31, IPC_CREAT | IPC_EXCL | 0600);
        unsigned char *p = attach(id, 0);
        p[7] = 19;
        if (!shmctl(id, IPC_RMID, NULL) && shmget(951, 0, 0) == -1 && errno == ENOENT) {
            int other = shmget(951, 31, IPC_CREAT | IPC_EXCL | 0600);
            unsigned char *q = attach(other, 0);
            struct shmid_ds st;
            ok = other != id && !q[7] && p[7] == 19 && !shmctl(id, IPC_STAT, &st) &&
                 st.shm_segsz == 31 && st.shm_nattch == 1;
            q[7] = 37;
            ok = ok && p[7] == 19 && !shmdt(p) && shmctl(id, IPC_STAT, &st) == -1 &&
                 errno == EINVAL && q[7] == 37 && !shmdt(q) && !shmctl(other, IPC_RMID, NULL);
        }'''
    yield 'shmctl', 'invalid command preserves contents', START + '''
        unsigned char *p = attach(id, 0);
        p[19] = 8;
        ok = shmctl(id, 9999, NULL) == -1 && errno == EINVAL && p[19] == 8 && !shmdt(p);'''
    yield 'shmctl', 'null metadata buffer', START + '''
        ok = shmctl(id, IPC_STAT, NULL) == -1 && errno == EFAULT;'''
