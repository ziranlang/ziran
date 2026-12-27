"""Compare numeric address and service handling with Android libc."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_numeric


if __name__ == '__main__':
    observe(lambda: verify(ndk_numeric))
