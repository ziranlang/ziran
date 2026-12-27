"""Android timezone objects, local calendar conversions and process settings."""

import ndk_io
import ndk_zone_cases

SUITES = (ndk_zone_cases,)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ('modules/time/tzif.h', 'modules/time/zone.h', 'modules/time/gregorian.h',
                 'modules/time/zone-file.h', 'modules/time/clock-host.c', 'modules/time/clock-host.h',
                 'modules/time/native.json', 'modules/host/clib.c', 'modules/host/native.json',
                 'tools/runner/register.c', 'build/zx-modules.so')
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
