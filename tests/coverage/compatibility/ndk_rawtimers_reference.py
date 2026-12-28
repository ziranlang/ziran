"""Check kernel timer IDs against static LP32 Bionic libc."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_rawtimers


if __name__ == '__main__':
    observe(lambda: verify(ndk_rawtimers, lp32=True))
