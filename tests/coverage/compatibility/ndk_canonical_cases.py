"""Resolve existing paths and move or exchange directory entries."""


def declarations():
    yield '#include <fcntl.h>'
    yield '#include <unistd.h>'
    yield '#include <sys/stat.h>'
    yield '#include <limits.h>'


TREE = '''
    if (mkdir("tree", 0700) || mkdir("tree/a", 0700) || mkdir("tree/b", 0700)) return 60;
    int a = open("tree/a", O_RDONLY | O_DIRECTORY), b = open("tree/b", O_RDONLY | O_DIRECTORY);
    if (a < 0 || b < 0 || chdir("tree")) return 61;
    int fd = openat(a, "one", O_RDWR | O_CREAT | O_EXCL, 0600);
    if (fd < 0 || write(fd, "xy", 2) != 2 || close(fd)) return 62;
    char out[PATH_MAX];
'''
CLEAN = '''
    if (close(a) || close(b) || unlink("a/one") || rmdir("a") || rmdir("b") ||
        chdir("..") || rmdir("tree")) return 63;
'''


def checks():
    for path in ('./a//one', 'b/../a/one', 'b/pointer', 'via/one'):
        for allocate in (False, True):
            target = 'NULL' if allocate else 'out'
            yield 'realpath', f'{path} into {target}', TREE + f'''
                if (symlink("../a/one", "b/pointer") || symlink("a", "via")) return 64;
                char cwd[PATH_MAX];
                if (!getcwd(cwd, sizeof cwd) || strlen(cwd) + 7 > sizeof cwd) return 65;
                strcat(cwd, "/a/one");
                char *value = realpath("{path}", {target});
                ok = value {'!= NULL' if allocate else '== out'} && !strcmp(cwd, value);
                {'free(value);' if allocate else ''}
                if (unlink("b/pointer") || unlink("via")) return 66;''' + CLEAN
    for path, error in [('', 'ENOENT'), ('missing', 'ENOENT'), ('missing/..', 'ENOENT'),
                        ('a/one/', 'ENOTDIR'), ('dangling', 'ENOENT'), ('loop', 'ELOOP')]:
        yield 'realpath', 'invalid ' + path, TREE + f'''
            if (symlink("loop", "loop") || symlink("b/none", "dangling")) return 67;
            errno = 0;
            ok = !realpath("{path}", out) && errno == {error};
            if (unlink("loop") || unlink("dangling")) return 68;''' + CLEAN
    for flags in ['0', 'RENAME_NOREPLACE']:
        yield 'renameat2', 'move across directories ' + flags, TREE + f'''
            ok = !renameat2(a, "one", b, "two", {flags}) && access("a/one", F_OK) == -1 &&
                 errno == ENOENT && !access("b/two", F_OK);
            if (renameat(b, "two", a, "one")) return 69;''' + CLEAN
    for flags, error in [('RENAME_NOREPLACE', 'EEXIST'), ('RENAME_EXCHANGE | RENAME_NOREPLACE', 'EINVAL'),
                         ('0x1000', 'EINVAL')]:
        yield 'renameat2', 'preserve both entries on error ' + flags, TREE + f'''
            if (symlinkat("../a/one", b, "two")) return 70;
            errno = 0;
            ok = renameat2(a, "one", b, "two", {flags}) == -1 && errno == {error} &&
                 readlink("b/two", out, sizeof out) == 8 && !memcmp(out, "../a/one", 8) && !access("a/one", F_OK);
            if (unlink("b/two")) return 71;''' + CLEAN
    for source, dest, error in [('a, "one"', 'b, "absent"', 'ENOENT'), ('-1, "one"', 'b, "absent"', 'EBADF'),
                                ('AT_FDCWD, "a"', 'a, "one"', 'EINVAL')]:
        yield 'renameat2', f'invalid exchange {source} {dest}', TREE + f'''
            errno = 0;
            ok = renameat2({source}, {dest}, RENAME_EXCHANGE) == -1 && errno == {error} &&
                 !access("a/one", F_OK);''' + CLEAN
    yield 'renameat2', 'exchange subtrees and preserve cwd and directory handles', TREE + '''
        if (chdir("a")) return 72;
        ok = !renameat2(AT_FDCWD, "../a", AT_FDCWD, "../b", RENAME_EXCHANGE) &&
             getcwd(out, sizeof out) == out && strlen(out) >= 7 && !strcmp(out+strlen(out)-7, "/tree/b") &&
             !access("one", F_OK) && !faccessat(a, "one", F_OK, 0) && faccessat(b, "one", F_OK, 0) == -1 &&
             errno == ENOENT && !access("../b/one", F_OK);
        if (chdir("..") || renameat2(AT_FDCWD, "b", AT_FDCWD, "a", RENAME_EXCHANGE)) return 73;''' + CLEAN
    yield 'renameat2', 'exchange regular file with directory and reverse', TREE + '''
        struct stat info;
        ok = !renameat2(a, "one", AT_FDCWD, "b", RENAME_EXCHANGE) &&
             !stat("a/one", &info) && S_ISDIR(info.st_mode) && !stat("b", &info) &&
             S_ISREG(info.st_mode) && info.st_size == 2;
        if (renameat2(a, "one", AT_FDCWD, "b", RENAME_EXCHANGE)) return 74;''' + CLEAN
