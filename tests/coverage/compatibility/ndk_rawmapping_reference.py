"""Verify mmap2 on i686 and check the ARMv7 link."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_rawmapping


if __name__ == '__main__':
    observe(lambda: verify(ndk_rawmapping, lp32=True))
