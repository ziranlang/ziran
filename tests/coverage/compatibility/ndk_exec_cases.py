"""Replace or spawn only the probe itself, with controlled arguments and environment."""

EXEC = {
    'execl': 'execl(file, args[0], args[1], args[2], args[3], (char *)NULL)',
    'execle': 'execle(file, args[0], args[1], args[2], args[3], (char *)NULL, env)',
    'execlp': 'execlp(file, args[0], args[1], args[2], args[3], (char *)NULL)',
    'execv': 'execv(file, args)',
    'execve': 'execve(file, args, env)',
    'execvp': 'execvp(file, args)',
    'execvpe': 'execvpe(file, args, env)',
    'fexecve': 'fexecve(fd, args, env)',
}


def declarations():
    yield '#include <fcntl.h>'
    yield '#include <unistd.h>'
    yield '#include <spawn.h>'
    yield r'''
    static char *self_path, *self_name;
    static int child_result(int argc, char **argv) {
        const char *stage = getenv("NDK_CHILD_STAGE");
        if (argc != 4 || !stage || strcmp(argv[0], "ndk-child") ||
            strcmp(argv[1], "two words") || strcmp(argv[2], "") || strcmp(argv[3], "last")) return 51;
        if (!strcmp(stage, "inherited")) return 52;
        if (!strcmp(stage, "explicit")) return 53;
        if (!strcmp(stage, "redirect")) return write(STDOUT_FILENO, "ok", 2) == 2 ? 58 : 59;
        return 54;
    }
    static char *args[] = {"ndk-child", "two words", "", "last", NULL};
    static char *env[] = {"NDK_CHILD_STAGE=explicit", "PATH=.", NULL};'''


def checks():
    for name, call in EXEC.items():
        explicit = name.endswith('e')
        target = 'self_name' if name in ('execlp', 'execvp', 'execvpe') else 'self_path'
        for missing in (False, True):
            file = '"ndk-no-such-child"' if missing else target
            setup = f'char *file = {file};'
            error = 'ENOENT'
            if name == 'fexecve':
                setup = 'int fd = -1;' if missing else 'int fd = open(self_path, O_RDONLY); if (fd < 0) _exit(55);'
                error = 'EBADF'
            expected = 56 if missing else (53 if explicit else 52)
            label = 'invalid descriptor' if missing and name == 'fexecve' else 'missing executable'
            if not missing:
                label = 'ordered arguments and ' + ('explicit environment' if explicit else 'inherited environment')
            yield name, label, f'''
                pid_t pid = fork();
                if (pid == 0) {{
                    {setup}
                    errno = 0;
                    int rc = {call};
                    _exit(rc == -1 && errno == {error} ? 56 : 57);
                }}
                ok = reaped(pid, {expected});'''
    for name, path in [('posix_spawn', 'self_path'), ('posix_spawnp', 'self_name')]:
        yield name, 'new process receives explicit environment and ordered arguments', f'''
            pid_t pid = -1;
            if ({name}(&pid, {path}, NULL, NULL, args, env)) abort();
            ok = reaped(pid, 53);'''
        yield name, 'redirect child stdout without replacing parent stdout', f'''
            int fds[2];
            posix_spawn_file_actions_t actions;
            if (pipe(fds) || posix_spawn_file_actions_init(&actions) ||
                posix_spawn_file_actions_addclose(&actions, fds[0]) ||
                posix_spawn_file_actions_adddup2(&actions, fds[1], STDOUT_FILENO) ||
                posix_spawn_file_actions_addclose(&actions, fds[1])) abort();
            char *redirect[] = {{"NDK_CHILD_STAGE=redirect", "PATH=.", NULL}};
            pid_t pid = -1;
            if ({name}(&pid, {path}, &actions, NULL, args, redirect)) abort();
            if (posix_spawn_file_actions_destroy(&actions) || close(fds[1])) abort();
            char reply[3];
            ok = reaped(pid, 58) && read(fds[0], reply, sizeof reply) == 2 &&
                 !memcmp(reply, "ok", 2) && read(fds[0], reply, 1) == 0;
            if (close(fds[0])) abort();'''
        # Bionic reports a successful spawn, with the exec error in the child.
        yield name, 'missing executable exits with status 127', f'''
            pid_t pid = -1;
            if ({name}(&pid, "ndk-no-such-child", NULL, NULL, args, env)) abort();
            ok = reaped(pid, 127);'''
