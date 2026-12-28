"""Android system C++ ABI calls from the pinned NDK libstdc++.a."""

from hashlib import sha256
import json
import signal
import subprocess

import ndk_cxx_cases
import ndk_io
import ndk_targets as targets

SUITES = (ndk_cxx_cases,)
INPUTS = (*SUITES, ndk_io)
ARCHIVES = {
    targets.X86: {'libstdc++.a': 'fa78b1b25c75101e852c8c73653d5fbd7a9b6d569194a97704dd6fab2551a887'},
    targets.X64: {'libstdc++.a': '078cc411c4cf4a52ee4c5d3ba9b474c5f0eb057a1f208e7b7113f4997fdf442c'},
    targets.ARM64: {'libstdc++.a': '8bbe83eaffb3cc89be0b6e01fe148c255aa5a0accd02b76372f0aee7f1654c8d'},
    targets.ARM: {'libstdc++.a': 'ba06ce6fe8f534345dbce1b4afbb40d23b867bd267cc6c83a188bf64b0da2d01'},
}


DIAGNOSTIC = 'Pure virtual function called. Are you calling virtual methods from a destructor?'


def groups():
    checks = ndk_io.groups(SUITES)
    checks['__cxa_pure_virtual'] = ['diagnostic and SIGABRT without normal exit cleanup']
    return checks


LIBRARIES = dict.fromkeys(groups(), 'libstdc++.so')


def program():
    # Terminate last so the same process can report the other checks first.
    main = ndk_io.program(SUITES).removesuffix('  return 0;\n}\n')
    return main + """  if (atexit(normal_exit) || fflush(stdout)) return 91;
  __cxa_pure_virtual();
  return 92;
}
"""


def parse(text):
    body, last = text.removesuffix('\n').rsplit('\n', 1)
    if last not in ('__cxa_pure_virtual 0', '__cxa_pure_virtual 1'):
        raise ValueError('Invalid pure virtual result')
    return {**ndk_io.parse(body, SUITES), '__cxa_pure_virtual': [int(last[-1])]}


def observe_exit(command):
    result = subprocess.run(command, capture_output=True, text=True, timeout=30)
    # Failed nothrow requests can log allocator errors before the call.
    # Match the complete ABI diagnostic independently of libc logging.
    ok = (result.returncode == -signal.SIGABRT and
          result.stderr.splitlines().count(DIAGNOSTIC) == 1 and 'normal exit' not in result.stderr)
    return result.stdout + f'__cxa_pure_virtual {int(ok)}\n'


def supervised_program(source):
    """Keep waitpid on the device. ADB loses the distinction between exit(134) and SIGABRT."""
    return '#define main probe_main\n' + source + '\n#undef main\n' + r"""
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

static int diagnostic_matches(int fd) {
    char log[4096];
    size_t used = 0;
    for (;;) {
        ssize_t n = read(fd, log + used, sizeof(log) - used);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) return 0;
        if (n == 0) break;
        used += (size_t)n;
        if (used == sizeof(log)) return 0;
    }
    if (memchr(log, 0, used)) return 0;
    log[used] = 0;
    if (strstr(log, "normal exit")) return 0;
    int count = 0;
    char *state = NULL;
    for (char *line = strtok_r(log, "\n", &state); line; line = strtok_r(NULL, "\n", &state)) {
        if (strcmp(line, EXPECTED_DIAGNOSTIC) == 0) count++;
    }
    return count == 1;
}

int main(void) {
    int channel[2];
    if (pipe(channel) < 0) return 93;
    pid_t child = fork();
    if (child < 0) return 94;
    if (child == 0) {
        struct rlimit limit = {0, 0};
        close(channel[0]);
        if (setrlimit(RLIMIT_CORE, &limit) || dup2(channel[1], STDERR_FILENO) < 0) _exit(95);
        close(channel[1]);
        exit(probe_main());
    }
    close(channel[1]);
    int diagnostic = diagnostic_matches(channel[0]);
    close(channel[0]);
    int status;
    pid_t reaped;
    do {
        reaped = waitpid(child, &status, 0);
    } while (reaped < 0 && errno == EINTR);
    if (reaped != child) return 96;
    int ok = diagnostic && WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT;
    printf("__cxa_pure_virtual %d\n", ok);
    return 0;
}
""".replace('EXPECTED_DIAGNOSTIC', json.dumps(DIAGNOSTIC))


def build(tools, abi, source, names):
    archive = tools / 'sysroot/usr/lib' / abi / 'libstdc++.a'
    if sha256(archive.read_bytes()).hexdigest() != ARCHIVES[abi][archive.name]:
        raise ValueError(f'{abi} NDK libstdc++ archive mismatch')
    target = 'armv7a-linux-androideabi' if abi == targets.ARM else abi
    compiler = [tools / 'bin/clang', '--target=' + target + '35']
    obj = source.parent / (abi + '.o')
    binary = source.parent / abi
    compile_flags = [*compiler, '-std=c99', '-O2', '-fno-builtin', '-c', '-o', obj]
    if abi == targets.ARM:
        subprocess.run([*compile_flags, '-x', 'c', '-'], input=supervised_program(source.read_text()),
                       text=True, check=True)
    else:
        subprocess.run([*compile_flags, source], check=True)
    symbols = targets.exported_names(abi, names).keys()
    traces = ['-Wl,--trace-symbol=' + name for name in sorted(symbols)]
    lines = subprocess.check_output([*compiler, '-static', obj, archive, '-Wl,--wrap=free',
                                     *traces, '-o', binary], text=True).splitlines()
    references = {line.split()[-1] for line in lines if line.startswith(f'{obj}: reference to ')}
    definitions = {line.split()[-1] for line in lines if line.startswith(f'{archive}(') and
                   '): definition of ' in line}
    missing = symbols - (references & definitions)
    if missing:
        raise ValueError(f'{abi} missing pinned libstdc++ exports: {sorted(missing)}')
    headers = subprocess.check_output([tools / 'bin/llvm-readelf', '-l', binary], text=True)
    if 'INTERP' in headers or 'DYNAMIC' in headers:
        raise ValueError(f'{abi} requires dynamic libraries')
    return binary
