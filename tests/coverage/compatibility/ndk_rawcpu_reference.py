"""Verify the LP32 CPU query on i686 and check the ARMv7 archive link."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_rawcpu


if __name__ == '__main__':
    observe(lambda: verify(ndk_rawcpu, lp32=True))
