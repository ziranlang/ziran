"""Verify LP32 child exit and wait on i686 and check the ARMv7 link."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_rawchildren


if __name__ == '__main__':
    observe(lambda: verify(ndk_rawchildren, lp32=True))
