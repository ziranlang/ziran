"""Exercise legacy timeout exports on i686 and check the ARMv7 link."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_lp32locks


if __name__ == '__main__':
    observe(lambda: verify(ndk_lp32locks, lp32=True))
