"""Verify each service API against pinned Android libc archives."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_services


if __name__ == '__main__':
    observe(lambda: verify(ndk_services))
