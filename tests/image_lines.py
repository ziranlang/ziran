"""The table of source lines at the end of a ZX01 image.

Lines differ between the languages by nature. Tests that compare the images of one
program compare everything but this table.
"""
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'spec/zx-spec/tests'))
import canonical  # noqa: E402

LINES = 32  # The feature bit of the table.


def without_lines(data):
    """The image without its table of source lines, which comes last when there is one."""
    features, = struct.unpack_from('<I', data, 12)
    if not features & LINES:
        return data
    count = len(canonical.Image(data).functions)
    for start in range(len(data) - 4, 20, -4):
        size, = struct.unpack_from('<I', data, start)
        if size < count or start + 4 + size + -size % 4 != len(data):
            continue
        at = start + 4
        for _ in range(count):
            shift = length = 0
            while at < len(data) and data[at] & 128:
                length, shift, at = length | (data[at] & 127) << shift, shift + 7, at + 1
            if at < len(data):
                length |= data[at] << shift
            at += 1 + length
        if at == start + 4 + size:
            return data[:8] + struct.pack('<2I', start, features & ~LINES) + data[16:start]
    raise AssertionError('no table of lines')
