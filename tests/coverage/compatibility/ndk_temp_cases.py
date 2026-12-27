"""Observe temporary-file contracts without assuming specific generated names."""


def declarations():
    yield '#include <fcntl.h>'
    yield '#include <unistd.h>'
    yield '#include <sys/stat.h>'
    yield '''static int valid_name(const char *name, const char *suffix) {
        return !strncmp(name, "work-", 5) && strlen(name) == 11 + strlen(suffix) &&
               !strchr(name+5, '/') && !strcmp(name+11, suffix);
    }'''


def checks():
    yield 'mkdtemp', 'distinct private directories and caller buffers', '''
        char a[] = "work-XXXXXX", b[] = "work-XXXXXX";
        mode_t old = umask(0); struct stat sa, sb;
        if (mkdtemp(a) != a || mkdtemp(b) != b) return 2;
        umask(old);
        ok = valid_name(a, "") && valid_name(b, "") && strcmp(a, b) &&
             !stat(a, &sa) && !stat(b, &sb) && S_ISDIR(sa.st_mode) && S_ISDIR(sb.st_mode) &&
             (sa.st_mode & 0777) == 0700 && (sb.st_mode & 0777) == 0700;
        if (rmdir(a) || rmdir(b)) return 3;'''
    yield 'mkdtemp', 'absent parent', '''
        char a[] = "absent/work-XXXXXX"; errno = 0;
        ok = !mkdtemp(a) && errno == ENOENT;'''
    yield 'mkdtemp', 'too few placeholders', """
        char a[] = "work-XXXXX"; errno = 0;
        ok = !mkdtemp(a) && errno == EINVAL && !strcmp(a, "work-XXXXX");"""
    for width in ('', '64'):
        for suffix in ('', '.dat'):
            for flags in ('', 'O_APPEND | O_CLOEXEC'):
                name = 'mk' + ('o' if flags else '') + 'stemp' + ('s' if suffix else '') + width
                args = (', 4' if suffix else '') + (', ' + flags if flags else '')
                cloexec = 'FD_CLOEXEC' if flags else '0'
                append = 'O_APPEND' if flags else '0'
                yield name, 'two exclusive files, permissions, flags, offsets and data', f'''
                    char a[] = "work-XXXXXX{suffix}", b[] = "work-XXXXXX{suffix}";
                    mode_t old = umask(0); struct stat st;
                    int fd = {name}(a{args}), other = {name}(b{args});
                    umask(old);
                    if (fd < 0 || other < 0) return 4;
                    char data[4] = {{0}};
                    ok = valid_name(a, "{suffix}") && valid_name(b, "{suffix}") && strcmp(a, b) &&
                         !fstat(fd, &st) && S_ISREG(st.st_mode) && (st.st_mode & 0777) == 0600 &&
                         !st.st_size && (fcntl(fd, F_GETFL) & (O_ACCMODE | O_APPEND)) == (O_RDWR | {append}) &&
                         fcntl(fd, F_GETFD) == {cloexec} && write(fd, "ab", 2) == 2 &&
                         !lseek(fd, 0, SEEK_SET) && write(fd, "c", 1) == 1 &&
                         pread(fd, data, sizeof data, 0) == {3 if flags else 2} &&
                         !strcmp(data, "{'abc' if flags else 'cb'}") && !read(other, data, 1);
                    if (close(fd) || close(other) || unlink(a) || unlink(b)) return 5;'''
                yield name, 'absent parent', f'''
                    char a[] = "absent/work-XXXXXX{suffix}"; errno = 0;
                    ok = {name}(a{args}) == -1 && errno == ENOENT;'''
                yield name, 'too few placeholders', f"""
                    char a[] = "work-XXXXX{suffix}"; errno = 0;
                    ok = {name}(a{args}) == -1 && errno == EINVAL && !strcmp(a, "work-XXXXX{suffix}");"""
                if flags:
                    for flag in ('O_RDWR', 'O_CREAT', 'O_NONBLOCK'):
                        bad = args.replace(flags, flag)
                        yield name, f'invalid flags {flag}', f"""
                            char a[] = "work-XXXXXX{suffix}"; errno = 0;
                            ok = {name}(a{bad}) == -1 && errno == EINVAL;"""
                    sync = args.replace(flags, 'O_SYNC')
                    yield name, 'synchronous writes', f"""
                        char a[] = "work-XXXXXX{suffix}";
                        int fd = {name}(a{sync});
                        if (fd < 0) return 6;
                        ok = (fcntl(fd, F_GETFL) & O_SYNC) == O_SYNC;
                        if (close(fd) || unlink(a)) return 7;"""
                if suffix:
                    for length in (32, -1):
                        bad = args.replace(', 4', f', {length}')
                        yield name, f'invalid suffix length {length}', f'''
                            char a[] = "work-XXXXXX.dat"; errno = 0;
                            ok = {name}(a{bad}) == -1 && errno == EINVAL;'''
