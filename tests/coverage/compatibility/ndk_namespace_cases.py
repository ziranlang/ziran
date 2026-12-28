"""Private UTS changes and worker-local file tables and creation masks."""


def declarations():
    yield '#include <fcntl.h>'
    yield '#include <pthread.h>'
    yield '#include <sched.h>'
    yield '#include <sys/stat.h>'
    yield '#include <sys/utsname.h>'
    yield '#include <unistd.h>'
    yield '''
    static ino_t current_uts(void) {
        struct stat info;
        if (stat("/proc/self/ns/uts", &info) || !info.st_ino) abort();
        return info.st_ino;
    }
    static void private_uts(void) {
        /* Never retain a descriptor for the launcher's UTS namespace. */
        ino_t before = current_uts();
        if (unshare(CLONE_NEWUTS) || current_uts() == before) abort();
    }
    static int names(const char *node, const char *domain) {
        struct utsname u;
        char host[128], suffix[128];
        return !uname(&u) && !gethostname(host, sizeof host) && !getdomainname(suffix, sizeof suffix) &&
               !strcmp(node, u.nodename) && !strcmp(host, node) &&
               !strcmp(domain, u.domainname) && !strcmp(suffix, domain);
    }
    static int change_namespace(int type) {
        private_uts();
        ino_t first = current_uts();
        int fd = open("/proc/self/ns/uts", O_RDONLY | O_CLOEXEC);
        if (fd < 0 || sethostname("ndk-first", 9) || setdomainname("one", 3)) abort();
        private_uts();
        ino_t second = current_uts();
        int ok = names("ndk-first", "one") && !sethostname("ndk-second", 10) &&
                 !setdomainname("two", 3) && names("ndk-second", "two");
        errno = 0;
        if (type == CLONE_NEWIPC) {
            ok = ok && setns(fd, type) == -1 && errno == EINVAL && current_uts() == second &&
                 names("ndk-second", "two");
        } else {
            ok = ok && !setns(fd, type) && current_uts() == first && names("ndk-first", "one");
        }
        if (close(fd)) abort();
        return ok;
    }
    struct worker_state { int fd, flags; };
    static void *separate(void *arg) {
        struct worker_state *s = arg;
        if (unshare(s->flags)) return NULL;
        if ((s->flags & CLONE_FILES) && (close(s->fd) || fcntl(s->fd, F_GETFD) != -1 || errno != EBADF))
            return NULL;
        if ((s->flags & CLONE_FS) && (umask(0077) != 0027 || umask(0077) != 0077)) return NULL;
        return arg;
    }
    static int worker(int flags) {
        int pipefd[2];
        if (pipe(pipefd)) abort();
        mode_t original = umask(0027);
        pthread_t thread;
        struct worker_state state = {pipefd[0], flags};
        void *result = NULL;
        if (pthread_create(&thread, NULL, separate, &state) || pthread_join(thread, &result)) abort();
        char byte;
        int ok = umask(original) == 0027 && result == &state && fcntl(pipefd[0], F_GETFD) == 0 &&
                 write(pipefd[1], "z", 1) == 1 && read(pipefd[0], &byte, 1) == 1 && byte == 'z';
        if (close(pipefd[0]) || close(pipefd[1])) abort();
        return ok;
    }'''


def checks():
    for flags in ('CLONE_FILES', 'CLONE_FS', 'CLONE_FILES | CLONE_FS'):
        yield 'unshare', 'worker separates ' + flags, f'ok = worker({flags});'
    yield 'unshare', 'new UTS namespace inherits both names', '''
        struct utsname before;
        if (uname(&before)) abort();
        private_uts();
        ok = names(before.nodename, before.domainname);'''
    for kind in ('CLONE_NEWUTS', '0', 'CLONE_NEWIPC'):
        yield 'setns', 'private UTS descriptor with type ' + kind, f'ok = change_namespace({kind});'
    yield 'setns', 'bad descriptor leaves namespace intact', '''
        ino_t before = current_uts();
        errno = 0;
        ok = setns(-1, CLONE_NEWUTS) == -1 && errno == EBADF && current_uts() == before;'''
    for name in ('sethostname', 'setdomainname'):
        for length in (0, 1, 12, 64, 65):
            node = name == 'sethostname'
            wanted = 'original' if length > 64 else 'q' * length
            host, domain = (wanted, 'keep') if node else ('keep', wanted)
            result = '== -1 && errno == EINVAL' if length > 64 else '== 0'
            yield name, f'explicit length {length} and unchanged sibling field', f'''
                private_uts();
                if (sethostname("{'original' if node else 'keep'}", {8 if node else 4}) ||
                    setdomainname("{'keep' if node else 'original'}", {4 if node else 8})) abort();
                char data[66];
                memset(data, 'q', sizeof data);
                errno = 0;
                ok = {name}(data, {length}) {result} && names("{host}", "{domain}");'''
