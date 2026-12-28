"""Verify native interface ownership before comparing it with the image."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_ifrelease


if __name__ == '__main__':
    observe(lambda: verify(ndk_ifrelease))
