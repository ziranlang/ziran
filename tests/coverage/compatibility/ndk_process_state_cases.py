"""Only inspect the probe's own executable, name and self-created variables."""

import ndk_auxv_cases
import ndk_environ_cases
import ndk_prctl_cases


def declarations():
    yield from ndk_prctl_cases.declarations()
    yield from ndk_auxv_cases.declarations()
    yield from ndk_environ_cases.declarations()


def checks():
    yield from ndk_auxv_cases.checks()
    yield from ndk_prctl_cases.checks()
    yield from ndk_environ_cases.checks()
