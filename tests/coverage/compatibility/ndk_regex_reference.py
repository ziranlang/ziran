"""Verify the regex checks on real Bionic archives before comparing executors."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_regex


def main():
    verify(ndk_regex)


if __name__ == '__main__':
    observe(main)
