"""Check the memstreams probe against static Android libc."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_memstreams


if __name__ == '__main__':
    observe(lambda: verify(ndk_memstreams))
