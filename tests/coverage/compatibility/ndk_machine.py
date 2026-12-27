"""Live Linux system, scheduler and resource queries on the Android C surface."""

import ndk_clock_timers
import ndk_configuration
import ndk_io
import ndk_machine_names
import ndk_machine_resources
import ndk_machine_scheduler
import ndk_machine_threads

SUITES = (ndk_machine_names, ndk_configuration, ndk_machine_resources, ndk_machine_scheduler,
          ndk_machine_threads, ndk_clock_timers)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ('modules/host/clib.c', 'modules/host/process_info.h', 'modules/host/native.json',
                 'modules/host/native.c', 'tools/runner/register.c', 'build/zx-modules.so')
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
