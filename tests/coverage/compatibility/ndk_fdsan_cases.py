"""Descriptor ownership changes in a single Bionic process."""


def declarations():
    yield '#include <android/fdsan.h>'
    yield '#include <fcntl.h>'
    yield '#include <unistd.h>'


START = '''
    enum android_fdsan_error_level old = android_fdsan_set_error_level(ANDROID_FDSAN_ERROR_LEVEL_FATAL);
    int fd = open("owned", O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd < 0 || unlink("owned")) return 30;
    uint64_t owner = android_fdsan_create_owner_tag(ANDROID_FDSAN_OWNER_TYPE_FILE, 2147483649ULL);
    uint64_t next = android_fdsan_create_owner_tag(ANDROID_FDSAN_OWNER_TYPE_DIR, 17);
'''
END = '''
    android_fdsan_set_error_level(old);
'''


def checks():
    get = 'android_fdsan_get_error_level'
    put = 'android_fdsan_set_error_level'
    for name in (get, put):
        for current, new in [('DISABLED', 'WARN_ONCE'), ('WARN_ONCE', 'WARN_ALWAYS'),
                             ('WARN_ALWAYS', 'FATAL'), ('FATAL', 'DISABLED')]:
            yield name, current + ' to ' + new, f'''
                enum android_fdsan_error_level old = {get}();
                enum android_fdsan_error_level prior = {put}(ANDROID_FDSAN_ERROR_LEVEL_{current});
                ok = old == prior && {get}() == ANDROID_FDSAN_ERROR_LEVEL_{current} &&
                     {put}(ANDROID_FDSAN_ERROR_LEVEL_{new}) == ANDROID_FDSAN_ERROR_LEVEL_{current} &&
                     {get}() == ANDROID_FDSAN_ERROR_LEVEL_{new};
                {put}(old);'''
    read = 'android_fdsan_get_owner_tag'
    exchange = 'android_fdsan_exchange_owner_tag'
    release = 'android_fdsan_close_with_tag'
    yield read, 'negative and out of range', f'ok = !{read}(-1) && !{read}(2147483647);'
    yield read, 'dup does not inherit ownership', START + f'''
        {exchange}(fd, 0, owner);
        int other = dup(fd);
        if (other < 0) return 31;
        ok = !{read}(other) && {read}(fd) == owner;
        if (close(other) || {release}(fd, owner)) return 32;''' + END
    # dup2/dup3 and close_range operate below Bionic's tagged close. The
    # tag stays with the number even when the kernel replaces its file.
    for op in ('dup2(other, fd)', 'dup3(other, fd, O_CLOEXEC)'):
        flag = 'FD_CLOEXEC' if 'dup3' in op else '0'
        yield read, 'replace owned descriptor via ' + op, START + f'''
            int other = open("owned", O_CREAT | O_EXCL | O_RDWR, 0600);
            if (other < 0 || unlink("owned") || write(other, "y", 1) != 1) return 38;
            {exchange}(fd, 0, owner);
            char byte = 0;
            ok = {op} == fd && fcntl(fd, F_GETFD) == {flag} &&
                 pread(fd, &byte, 1, 0) == 1 && byte == 'y' &&
                 {read}(fd) == owner && !{read}(other);
            if ({release}(fd, owner) || close(other)) return 39;''' + END
    for op in ('close_range(fd, fd, 0)', 'close(fd)'):
        disable = f'{put}(ANDROID_FDSAN_ERROR_LEVEL_DISABLED);' if op == 'close(fd)' else ''
        yield read, 'ownership after ' + op, START + f'''
            {exchange}(fd, 0, owner);
            {disable}
            if ({op}) return 40;
            errno = 0;
            ok = fcntl(fd, F_GETFD) == -1 && errno == EBADF && {read}(fd) == owner;
            int other = open("owned", O_CREAT | O_EXCL | O_RDWR, 0600);
            ok = ok && other == fd && {read}(other) == owner;
            if (other < 0 || unlink("owned") || {release}(other, owner)) return 41;''' + END
    yield exchange, 'acquire transfer and clear', START + f'''
        ok = !{read}(fd);
        {exchange}(fd, 0, owner);
        ok = ok && {read}(fd) == owner;
        {exchange}(fd, owner, next);
        ok = ok && {read}(fd) == next;
        {exchange}(fd, next, 0);
        ok = ok && !{read}(fd);
        if (close(fd)) return 33;''' + END
    yield exchange, 'disabled diagnostics still track ownership', START + f'''
        {put}(ANDROID_FDSAN_ERROR_LEVEL_DISABLED);
        {exchange}(fd, 0, owner);
        ok = {read}(fd) == owner;
        if ({release}(fd, owner)) return 34;''' + END
    yield release, 'close resets slot before reuse', START + f'''
        {exchange}(fd, 0, owner);
        if ({release}(fd, owner)) return 35;
        errno = 0;
        ok = !{read}(fd) && fcntl(fd, F_GETFD) == -1 && errno == EBADF;
        int other = open("owned", O_CREAT | O_EXCL | O_RDWR, 0600);
        ok = ok && other == fd && !{read}(other);
        if (other < 0 || unlink("owned") || close(other)) return 36;''' + END
    yield release, 'invalid untagged descriptor', f'errno = 0; ok = {release}(-1, 0) == -1 && errno == EBADF;'
    yield exchange, 'wrong expectation leaves ownership unchanged with checks disabled', START + f'''
        {put}(ANDROID_FDSAN_ERROR_LEVEL_DISABLED);
        {exchange}(fd, 0, owner);
        {exchange}(fd, 0, next);
        ok = {read}(fd) == owner;
        if ({release}(fd, owner)) return 37;''' + END


def violations():
    # Each violation uses an unlinked private file. No lookup or failed
    # setup is allowed to satisfy the signal assertion.
    return [START + 'android_fdsan_exchange_owner_tag(fd, 0, owner); ' + call
            for call in ('android_fdsan_exchange_owner_tag(fd, 0, next)', 'close(fd)',
                         'android_fdsan_close_with_tag(fd, next)')]
