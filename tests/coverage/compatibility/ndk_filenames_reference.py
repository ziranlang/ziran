"""Run isolated file name, IPC key and scheduler policy checks on Bionic."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_filenames
import ndk_priorities


def main():
    verify(ndk_filenames)
    verify(ndk_priorities)


if __name__ == '__main__':
    observe(main)
