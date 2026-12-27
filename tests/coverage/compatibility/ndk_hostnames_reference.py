"""Check numeric host records against the pinned Bionic archives."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_hostnames


if __name__ == '__main__':
    observe(lambda: verify(ndk_hostnames))
