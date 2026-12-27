"""Verify returning and terminating diagnostics with static Bionic archives."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_diagnostics
import ndk_err
import ndk_errx
import ndk_verr
import ndk_verrx


def main():
    for probe in (ndk_diagnostics, ndk_err, ndk_errx, ndk_verr, ndk_verrx):
        print(probe.__name__, flush=True)
        verify(probe)


if __name__ == '__main__':
    observe(main)
