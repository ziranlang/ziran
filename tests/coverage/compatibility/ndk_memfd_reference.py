"""Check anonymous file creation and seals against static Android libc."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_memfd


if __name__ == '__main__':
    observe(lambda: verify(ndk_memfd))
