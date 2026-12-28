"""Check main-thread destructor ordering against pinned static Bionic."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_threadexit


if __name__ == '__main__':
    observe(lambda: verify(ndk_threadexit))
