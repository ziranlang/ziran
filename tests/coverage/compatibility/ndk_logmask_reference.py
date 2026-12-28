"""Check log mask state against the pinned static Bionic libraries."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_logmask


if __name__ == '__main__':
    observe(lambda: verify(ndk_logmask))
