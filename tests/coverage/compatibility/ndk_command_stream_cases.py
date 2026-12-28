"""Only execute fixed shell builtins in the private PID namespace."""

import json


def declarations():
    yield '#include <fcntl.h>'
    yield '#include <signal.h>'
    yield '#include <sys/resource.h>'
    yield '#include <sys/wait.h>'
    yield '#include <unistd.h>'
    yield r'''
    static int descriptor(FILE *stream, int mode) {
        int fd = fileno(stream);
        int flags = fcntl(fd, F_GETFL);
        return flags != -1 && (flags & O_ACCMODE) == mode && fcntl(fd, F_GETFD) == FD_CLOEXEC;
    }
    static int closed(FILE *stream, int expected) {
        int fd = fileno(stream);
        int status = pclose(stream);
        errno = 0;
        return fd >= 0 && status == expected && fcntl(fd, F_GETFD) == -1 && errno == EBADF;
    }
    static int read_all(FILE *stream, const char *expected, size_t length) {
        char bytes[64];
        memset(bytes, 91, sizeof bytes);
        return length < sizeof bytes && fread(bytes, 1, sizeof bytes, stream) == length &&
               !memcmp(bytes, expected, length) && bytes[length] == 91 && feof(stream) && !ferror(stream);
    }
    static int duplex(const char *mode) {
        FILE *s = popen("IFS= read -r word && printf 'reply:%s' \"$word\"; exit 37", mode);
        if (!s) abort();
        int exchanged = descriptor(s, O_RDWR) && fputs("a b\\c\n", s) >= 0 && !fflush(s) &&
                        read_all(s, "reply:a b\\c", 11);
        return closed(s, 37 << 8) && exchanged;
    }'''


def checks():
    for mode in ('r', 're'):
        yield 'popen', f'{mode} binary output, EOF and descriptor flags', r'''
            FILE *s = popen("printf 'a\\000b\\n'", "MODE");
            if (!s) abort();
            int read_ok = descriptor(s, O_RDONLY) && read_all(s, "a\0b\n", 4);
            ok = closed(s, 0) && read_ok;'''.replace('MODE', mode)
    for mode in ('w', 'we'):
        yield 'popen', f'{mode} write exact line and observe child decision', r'''
            FILE *s = popen("IFS= read -r word && [ \"$word\" = 'left right' ] && exit 23; exit 24", "MODE");
            if (!s) abort();
            int wrote = descriptor(s, O_WRONLY) && fwrite("left right\n", 1, 11, s) == 11 && !fflush(s);
            ok = closed(s, 23 << 8) && wrote;'''.replace('MODE', mode)
    for mode in ('r+', 'w+'):
        yield 'popen', f'{mode} bidirectional request and reply', f'ok = duplex("{mode}");'
    yield 'popen', 'descriptor exhaustion fails without starting a child', '''
        struct rlimit saved, limited;
        if (getrlimit(RLIMIT_NOFILE, &saved)) abort();
        limited = saved;
        limited.rlim_cur = 3;
        if (setrlimit(RLIMIT_NOFILE, &limited)) abort();
        errno = 0;
        FILE *s = popen("exit 31", "r");
        int absent = !s, error = errno;
        if (setrlimit(RLIMIT_NOFILE, &saved)) abort();
        if (s) pclose(s);
        errno = 0;
        ok = absent && error == EMFILE && waitpid(-1, NULL, WNOHANG) == -1 && errno == ECHILD;'''
    for command, expected in [('exit 0', '0'), ('exit 127', '127 << 8'), ('exit 255', '255 << 8'),
                              ('exit 143', '143 << 8'), ('kill -TERM $$', 'SIGTERM')]:
        yield 'pclose', f'wait status for {command}', f'''
            FILE *s = popen({json.dumps(command)}, "r");
            if (!s) abort();
            ok = closed(s, {expected});'''
    yield 'pclose', 'flush buffered data and deliver EOF before waiting', r'''
        FILE *s = popen("IFS= read -r x && exit 10; [ \"$x\" = tail ] && exit 11; exit 12", "w");
        char buffer[128];
        if (!s || setvbuf(s, buffer, _IOFBF, sizeof buffer)) abort();
        int wrote = fputs("tail", s) >= 0;
        ok = closed(s, 11 << 8) && wrote;'''
    yield 'pclose', 'two concurrent children closed in reverse order', '''
        FILE *first = popen("printf first; exit 41", "r");
        FILE *second = popen("printf second; exit 42", "r");
        if (!first || !second) abort();
        int later = read_all(second, "second", 6);
        later = closed(second, 42 << 8) && later;
        int earlier = read_all(first, "first", 5);
        ok = closed(first, 41 << 8) && earlier && later;'''
    yield 'pclose', 'already reaped child still closes the stream', r'''
        FILE *s = popen("printf '%d\\n' \"$$\"; exit 47", "r");
        int pid = -1, status = -1;
        if (!s || fscanf(s, "%d", &pid) != 1 || pid <= 1) abort();
        int fd = fileno(s);
        int reaped = waitpid(pid, &status, 0) == pid && status == (47 << 8);
        errno = 0;
        /* Both pinned Bionic archives return zero status while leaving
           the unsuccessful wait's ECHILD in errno. */
        int missing = pclose(s) == 0 && errno == ECHILD;
        errno = 0;
        ok = reaped && missing && fd >= 0 && fcntl(fd, F_GETFD) == -1 && errno == EBADF;'''
