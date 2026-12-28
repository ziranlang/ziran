"""Verify LP32 signal actions on i686 and check the ARMv7 link."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_rawactions


if __name__ == '__main__':
    observe(lambda: verify(ndk_rawactions, lp32=True))
