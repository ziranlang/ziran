"""Check process names and environment mutation against static Android libc."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_environment


if __name__ == '__main__':
    observe(lambda: verify(ndk_environment))
