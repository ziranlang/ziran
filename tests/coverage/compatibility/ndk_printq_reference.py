"""Check DNS packet diagnostics on the pinned Bionic archives."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_printq


def main():
    verify(ndk_printq)


if __name__ == '__main__':
    observe(main)
