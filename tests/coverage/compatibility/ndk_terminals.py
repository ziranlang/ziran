"""Private pseudoterminal pairs, detached from the launching terminal."""

import ndk_io
import ndk_pty_cases
import ndk_termios_cases

SUITES = (ndk_pty_cases, ndk_termios_cases)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ('modules/host/clib.c', 'modules/host/terminals.h', 'modules/host/native.json',
                 'modules/host/native.c', 'tools/runner/register.c', 'build/zx-modules.so')
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)


# The Moto shell cannot perform some ioctls on the slave side. Keep all cases
# for each affected API together, including both successful and denied paths.
SLAVE_CONTROLS = frozenset({'unlockpt', 'openpty', 'tcsetattr', 'tcdrain', 'tcsendbreak', 'tcgetsid', 'tcflow'})
