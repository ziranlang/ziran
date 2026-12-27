"""Check the allocation probes on the pinned Bionic archives."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_alignment


def main():
    verify(ndk_alignment)


if __name__ == '__main__':
    observe(main)
