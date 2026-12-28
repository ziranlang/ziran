"""Use only shell builtins and the shell's own PID. No external fixtures."""

import json


def declarations():
    yield '#include <signal.h>'


def checks():
    for label, command, code in [
        ('empty command', '', 0),
        ('explicit success', 'exit 0', 0),
        ('nonzero exit', 'exit 7', 7),
        ('ordinary exit with the shell failure code', 'exit 127', 127),
        ('high bit set', 'exit 255', 255),
        ('last command succeeds', 'false; true', 0),
        ('last command fails', 'true; false', 1),
        ('conditional execution', 'false && exit 17; exit 31', 31),
        ('quoted variable and arithmetic', 'n=29; exit "$((n+14))"', 43),
        ('subshell status', '(exit 71); exit "$?"', 71),
        ('normal exit resembling a signal', 'exit 143', 143),
    ]:
        yield 'system', label, f'ok = system({json.dumps(command)}) == ({code} << 8);'
    # A shell killed by SIGTERM reports a signal in the low byte, distinct
    # from an ordinary exit with 128 + SIGTERM. Only the shell targets itself.
    yield 'system', 'shell terminated by signal', 'ok = system("kill -TERM $$") == SIGTERM;'
