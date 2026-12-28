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
    ]:
        yield 'system', label, f'ok = system({json.dumps(command)}) == ({code} << 8);'
    # Distinguish each signal from an ordinary exit with code 128 + signo.
    for signal, status in [('HUP', 129), ('KILL', 137), ('TERM', 143)]:
        yield 'system', f'normal exit {status}', f'ok = system("exit {status}") == ({status} << 8);'
        yield 'system', f'shell killed by SIG{signal}', f'ok = system("kill -{signal} $$") == SIG{signal};'
