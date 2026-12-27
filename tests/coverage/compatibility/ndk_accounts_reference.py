"""Exercise the Android account database on pinned Bionic archives."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_accounts


if __name__ == '__main__':
    observe(lambda: verify(ndk_accounts))
