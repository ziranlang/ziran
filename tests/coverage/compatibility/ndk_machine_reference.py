"""Check system and process queries against the pinned Bionic archives."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_machine


if __name__ == '__main__':
    observe(lambda: verify(ndk_machine))
