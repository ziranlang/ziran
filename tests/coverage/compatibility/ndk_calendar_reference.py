"""Compare both calendar parsing entry points in the pinned Bionic archives."""

import os

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_calendar


def main():
    os.environ['TZ'] = 'UTC0'
    verify(ndk_calendar)


if __name__ == '__main__':
    observe(main)
