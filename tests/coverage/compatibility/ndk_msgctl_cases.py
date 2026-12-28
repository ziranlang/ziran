"""Exercise queue metadata and changes, including byte and message limits."""


def declarations():
    yield '#include <sys/msg.h>'
    yield '#include <unistd.h>'
    yield '#include <sched.h>'
    yield '''
#ifdef __BIONIC__
#include <fcntl.h>
static int write_map(const char *path, const char *text) {
    int fd = open(path, O_WRONLY);
    if (fd < 0) return 0;
    size_t size = strlen(text);
    ssize_t written = write(fd, text, size);
    return !close(fd) && written == (ssize_t)size;
}
static int map_id(const char *path, unsigned id) {
    char line[64];
    snprintf(line, sizeof line, "%u %u 1", id, id);
    return write_map(path, line);
}
#endif
struct ctl_packet { long type; unsigned char data[16]; };
static int enqueue(int id, int size) {
    struct ctl_packet packet = {7, {21, 0, 31, 9}};
    return msgsnd(id, &packet, size, IPC_NOWAIT);
}
static int limit_queue(int id, int limit) {
    struct msqid_ds st;
    if (msgctl(id, IPC_STAT, &st)) return -1;
    st.msg_qbytes = limit;
    return msgctl(id, IPC_SET, &st);
}'''


START = '''
    int q = msgget(IPC_PRIVATE, 0600);
    if (q < 0) return 81;
    struct msqid_ds info;
    struct ctl_packet out;
    errno = 71;'''


def checks():
    yield 'msgctl', 'empty queue metadata and owner', START + '''
        ok = !msgctl(q, IPC_STAT, &info) && errno == 71 && info.msg_perm.mode == 0600 &&
             info.msg_perm.uid == geteuid() && info.msg_perm.gid == getegid() &&
             info.msg_perm.cuid == geteuid() && info.msg_perm.cgid == getegid() &&
             !info.msg_qnum && !info.msg_cbytes && info.msg_qbytes > 0 && info.msg_ctime > 0 &&
             !info.msg_lspid && !info.msg_lrpid && !info.msg_stime && !info.msg_rtime;'''
    for size in (0, 1, 3, 7, 16):
        yield 'msgctl', f'accounting around receive of {size} bytes', START + f'''
            ok = !enqueue(q, {size}) && !enqueue(q, 4) && !msgctl(q, IPC_STAT, &info) &&
                 info.msg_qnum == 2 && info.msg_cbytes == {size + 4} && info.msg_stime > 0 &&
                 info.msg_lspid == getpid() && !info.msg_lrpid && !info.msg_rtime &&
                 msgrcv(q, &out, 16, 0, IPC_NOWAIT) == {size} && !msgctl(q, IPC_STAT, &info) &&
                 info.msg_qnum == 1 && info.msg_cbytes == 4 && info.msg_lrpid == getpid() &&
                 info.msg_rtime > 0 && msgrcv(q, &out, 16, 0, IPC_NOWAIT) == 4 &&
                 !msgctl(q, IPC_STAT, &info) && !info.msg_qnum && !info.msg_cbytes && errno == 71;'''
    for mode in ('0400', '0600', '0640', '0666', '0777'):
        yield 'msgctl', f'set mode {mode} without changing queued data', START + f'''
            if (enqueue(q, 3)) return 82;
            if (!msgctl(q, IPC_STAT, &info)) {{
                info.msg_perm.mode = {mode};
                info.msg_qnum = 99;
                info.msg_cbytes = 42;
                ok = !msgctl(q, IPC_SET, &info) && !msgctl(q, IPC_STAT, &info) &&
                     info.msg_perm.mode == {mode} && info.msg_qnum == 1 && info.msg_cbytes == 3 &&
                     msgrcv(q, &out, 16, 0, IPC_NOWAIT) == 3 && out.type == 7 &&
                     out.data[0] == 21 && out.data[1] == 0 && out.data[2] == 31;
            }}'''
    for size in (1, 3, 8, 16):
        yield 'msgctl', f'limit of {size} bytes and release by read', START + f'''
            ok = !limit_queue(q, {size}) && !msgctl(q, IPC_STAT, &info) && info.msg_qbytes == {size} &&
                 !enqueue(q, {size}) && enqueue(q, 1) == -1 && errno == EAGAIN &&
                 msgrcv(q, &out, 16, 0, IPC_NOWAIT) == {size} && !enqueue(q, 1);'''
    yield 'msgctl', 'limit also bounds zero-length messages', START + '''
        ok = !limit_queue(q, 2) && !enqueue(q, 0) && !enqueue(q, 0) &&
             enqueue(q, 0) == -1 && errno == EAGAIN && !msgctl(q, IPC_STAT, &info) &&
             info.msg_qnum == 2 && !info.msg_cbytes && !msgrcv(q, &out, 0, 0, IPC_NOWAIT) && !enqueue(q, 0);'''
    yield 'msgctl', 'lower limit preserves overfull queue', START + '''
        ok = !enqueue(q, 7) && !limit_queue(q, 0) && !msgctl(q, IPC_STAT, &info) &&
             info.msg_cbytes == 7 && info.msg_qnum == 1 && !info.msg_qbytes &&
             enqueue(q, 0) == -1 && errno == EAGAIN && msgrcv(q, &out, 16, 0, IPC_NOWAIT) == 7 &&
             !limit_queue(q, 8) && !enqueue(q, 8);'''
    for op in ('IPC_SET', 'IPC_STAT'):
        yield 'msgctl', f'{op} rejects null metadata without losing data', START + f'''
            ok = !enqueue(q, 4) && msgctl(q, {op}, NULL) == -1 && errno == EFAULT &&
                 msgrcv(q, &out, 16, 0, IPC_NOWAIT) == 4 && out.data[3] == 9;'''
    for op in ('IPC_STAT', 'IPC_RMID', 'IPC_SET'):
        yield 'msgctl', f'{op} rejects removed handle', START + f'''
            ok = !enqueue(q, 4) && !msgctl(q, IPC_RMID, NULL) && errno == 71 &&
                 msgctl(q, {op}, &info) == -1 && errno == EINVAL;'''
    yield 'msgctl', 'key reused only for a new independent queue', '''
        key_t key = 0x2671;
        int a = msgget(key, IPC_CREAT | IPC_EXCL | 0600);
        if (a < 0 || enqueue(a, 3)) return 83;
        if (!msgctl(a, IPC_RMID, NULL) && msgget(key, 0) == -1 && errno == ENOENT) {
            int b = msgget(key, IPC_CREAT | IPC_EXCL | 0600);
            struct msqid_ds info;
            ok = b >= 0 && b != a && !msgctl(b, IPC_STAT, &info) && !info.msg_qnum &&
                 !info.msg_cbytes && msgctl(a, IPC_STAT, &info) == -1 && errno == EINVAL;
        }'''
    yield 'msgctl', 'invalid control preserves pending payload', START + '''
        ok = !enqueue(q, 4) && msgctl(q, 0x7fff, &info) == -1 && errno == EINVAL &&
             msgrcv(q, &out, 16, 0, IPC_NOWAIT) == 4 && out.data[3] == 9;'''
