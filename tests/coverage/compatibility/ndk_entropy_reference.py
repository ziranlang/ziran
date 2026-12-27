"""Check entropy API postconditions on the pinned Android archives."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_entropy


if __name__ == '__main__':
    observe(lambda: verify(ndk_entropy))
