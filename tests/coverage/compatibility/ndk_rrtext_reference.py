"""Check the record presentation probes on the pinned Bionic archives."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_rrtext


def main():
    verify(ndk_rrtext)


if __name__ == '__main__':
    observe(main)
