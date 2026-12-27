"""Check offline DNS location codecs against both pinned Bionic archives."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_loc


if __name__ == '__main__':
    observe(lambda: verify(ndk_loc))
