"""Run our Linux breakpoint fixture under a parent debugger and resume once."""
import ctypes
import os
import signal
import sys

PTRACE_TRACEME = 0
PTRACE_CONT = 7
libc = ctypes.CDLL(None, use_errno=True)


def trace(operation, pid, sig=0):
    if libc.ptrace(operation, pid, 0, sig) == -1:
        raise OSError(ctypes.get_errno(), 'ptrace')


pid = os.fork()
if pid == 0:
    trace(PTRACE_TRACEME, 0)
    os.execvp(sys.argv[1], sys.argv[1:])

# The first trap is exec itself. Forward unrelated signals to the child.
traps = 0
while True:
    _, status = os.waitpid(pid, 0)
    if not os.WIFSTOPPED(status):
        if os.waitstatus_to_exitcode(status) != 0 or traps != 2:
            raise SystemExit(f'expected a breakpoint and clean exit, got {traps} traps and {status=}')
        break
    sig = os.WSTOPSIG(status)
    if sig == signal.SIGTRAP:
        traps += 1
        sig = 0
    trace(PTRACE_CONT, pid, sig)
