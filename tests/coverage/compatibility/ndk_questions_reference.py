"""Check offline DNS question APIs against both pinned Bionic archives."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_questions


if __name__ == '__main__':
    observe(lambda: verify(ndk_questions))
