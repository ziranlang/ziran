"""Compare binary user attributes through descriptors, names and symbolic links."""


def declarations():
    yield '#include <sys/xattr.h>'
    yield '#include <sys/stat.h>'
    yield '#include <fcntl.h>'
    yield '#include <unistd.h>'


OPEN = '''
    int fd = open("attr", O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd < 0 || symlink("attr", "sym")) return 50;
    unsigned char data[] = {1, 0, 255, 2};
    char out[64]; memset(out, '!', sizeof out); errno = 0;
'''
CLOSE = '''
    if (close(fd) || unlink("attr") || unlink("sym")) return 51;
'''
SEED = OPEN + '''
    if (fsetxattr(fd, "user.a", data, sizeof data, XATTR_CREATE)) return 52;
    errno = 0;
'''


def checks():
    # Follow a symbolic link for ordinary path calls. Test no-follow APIs
    # on the underlying file first, then on the link itself separately.
    for prefix, target in [('', '"sym"'), ('l', '"attr"'), ('f', 'fd')]:
        put, get, remove, names = (prefix + op + 'xattr' for op in ('set', 'get', 'remove', 'list'))
        path = target + ', "user.a"'
        yield put, 'create binary value', OPEN + f'''
            ok = !{put}({path}, data, 4, XATTR_CREATE) && fgetxattr(fd, "user.a", out, 4) == 4 &&
                 !memcmp(data, out, 4) && out[4] == '!';''' + CLOSE
        yield put, 'replace with shorter value', SEED + f'''
            ok = !{put}({path}, data+2, 2, XATTR_REPLACE) && fgetxattr(fd, "user.a", out, 4) == 2 &&
                 !memcmp(data+2, out, 2) && out[2] == '!';''' + CLOSE
        yield put, 'empty value still exists', SEED + f'''
            ok = !{put}({path}, NULL, 0, 0) && fgetxattr(fd, "user.a", out, 4) == 0 && out[0] == '!';''' + CLOSE
        yield put, 'replace missing', OPEN + f'ok = {put}({path}, data, 1, XATTR_REPLACE) == -1 && errno == ENODATA;' + CLOSE
        for flag, error in [('XATTR_CREATE', 'EEXIST'), ('4', 'EINVAL')]:
            yield put, 'failed update with ' + flag, SEED + f'''
                ok = {put}({path}, data, 1, {flag}) == -1 && errno == {error} &&
                     fgetxattr(fd, "user.a", out, 4) == 4 && !memcmp(out, data, 4);''' + CLOSE
        yield get, 'length followed by exact buffer', SEED + f'''
            ok = {get}({path}, NULL, 0) == 4 && {get}({path}, out, 4) == 4 &&
                 !memcmp(data, out, 4) && out[4] == '!';''' + CLOSE
        yield get, 'missing', OPEN + f'ok = {get}({path}, out, 4) == -1 && errno == ENODATA;' + CLOSE
        yield get, 'short buffer', SEED + f"ok = {get}({path}, out, 3) == -1 && errno == ERANGE && out[0] == '!';" + CLOSE
        yield names, 'two distinct nul-terminated names', SEED + f'''
            if (fsetxattr(fd, "user.b", NULL, 0, 0)) return 53;
            ok = {names}({target}, NULL, 0) == 14 && {names}({target}, out, 14) == 14 && out[14] == '!' &&
                 (!memcmp(out, "user.a\\0user.b", 14) || !memcmp(out, "user.b\\0user.a", 14));''' + CLOSE
        yield names, 'short buffer', SEED + f'ok = {names}({target}, out, 6) == -1 && errno == ERANGE;' + CLOSE
        yield names, 'blank file', OPEN + f'ok = {names}({target}, out, sizeof out) == 0;' + CLOSE
        yield remove, 'remove only named value', SEED + f'''
            if (fsetxattr(fd, "user.b", data, 1, 0)) return 54;
            ok = !{remove}({path}) && fgetxattr(fd, "user.a", out, 4) == -1 && errno == ENODATA &&
                 fgetxattr(fd, "user.b", out, 4) == 1 && out[0] == 1;''' + CLOSE
        yield remove, 'missing', OPEN + f'ok = {remove}({path}) == -1 && errno == ENODATA;' + CLOSE
        bad, error = ('-1', 'EBADF') if prefix == 'f' else ('"missing"', 'ENOENT')
        for op, args in [(put, ', "user.a", "v", 1, 0'), (get, ', "user.a", NULL, 0'),
                         (names, ', NULL, 0'), (remove, ', "user.a"')]:
            yield op, 'missing target', f'errno = 0; ok = {op}({bad}{args}) == -1 && errno == {error};'
    for op, args, error in [('lsetxattr', ', data, 4, 0', 'EPERM'), ('lgetxattr', ', out, 4', 'ENODATA'),
                            ('lremovexattr', '', 'EPERM')]:
        yield op, 'link leaves target unchanged', SEED + f'''
            ok = {op}("sym", "user.a"{args}) == -1 && errno == {error} &&
                 fgetxattr(fd, "user.a", out, 4) == 4 && !memcmp(data, out, 4);''' + CLOSE
    yield 'llistxattr', 'link has no user attributes', SEED + 'ok = llistxattr("sym", out, sizeof out) == 0;' + CLOSE
    yield 'fgetxattr', 'retain through hard links and last unlink', SEED + '''
        if (link("attr", "alias") || unlink("attr")) return 55;
        ok = getxattr("alias", "user.a", out, 4) == 4 && !memcmp(data, out, 4);
        if (unlink("alias") || unlink("sym")) return 56;
        memset(out, 0, sizeof out);
        ok = ok && fgetxattr(fd, "user.a", out, 4) == 4 && !memcmp(data, out, 4);
        if (close(fd)) return 57;'''
    for key, error in [('', 'ERANGE'), ('user.', 'EINVAL'), ('other.a', 'EOPNOTSUPP'),
                       ('user.' + 'a' * 251, 'ERANGE')]:
        yield 'setxattr', 'invalid key ' + (key if len(key) < 20 else 'too long'), OPEN + f'''
            ok = setxattr("attr", "{key}", data, 4, 0) == -1 && errno == {error} &&
                 flistxattr(fd, NULL, 0) == 0;''' + CLOSE
    yield 'setxattr', 'directory survives rename', '''
        if (mkdir("directory", 0700)) return 58;
        char v[4];
        ok = !setxattr("directory", "user.color", "blue", 4, 0) && !rename("directory", "moved") &&
             getxattr("moved", "user.color", v, sizeof v) == 4 && !memcmp(v, "blue", 4);
        if (rmdir("moved")) return 59;'''
