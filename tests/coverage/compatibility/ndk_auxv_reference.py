"""Verify the full auxiliary vector probe on i686 and x86-64 and link ARMv7."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_auxv


if __name__ == '__main__':
    observe(lambda: verify(ndk_auxv))
