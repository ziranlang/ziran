"""Run child lifecycle and self-exec checks in the private Bionic PID namespace."""

import ndk_child_cases
import ndk_exec_cases
import ndk_io

# Register atfork callbacks last so they cannot affect exec or spawn cases.
SUITES = (ndk_exec_cases, ndk_child_cases)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    source = ndk_io.program(SUITES)
    entry = 'int main(void) {'
    if source.count(entry) != 1:
        raise ValueError('Missing child probe entry point')
    return source.replace(entry, '''int main(int argc, char **argv) {
    if (argc != 1 || getenv("NDK_CHILD_STAGE")) return child_result(argc, argv);
    self_path = argv[0];
    self_name = strrchr(self_path, '/');
    if (!self_name || setenv("PATH", ".", 1) || setenv("NDK_CHILD_STAGE", "inherited", 1)) return 82;
    ++self_name;''')


def parse(text):
    return ndk_io.parse(text, SUITES)


if __name__ == '__main__':
    import sys
    from ndk_children import observe
    from ndk_libc_reference import verify

    observe(lambda: verify(sys.modules[__name__]))
