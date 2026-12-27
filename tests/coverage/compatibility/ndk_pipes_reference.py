"""Check pipe transfers and advisory locks against static Android libc."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_pipes


if __name__ == '__main__':
    observe(lambda: verify(ndk_pipes))
