"""Copy a Windows console executable as one for the GUI subsystem.

ziran-runw.exe is ziran-run.exe with only the optional header's Subsystem
field changed, so Windows opens no console for it. The loader does not check
the checksum of an executable, and a second link would only repeat the first.
"""
from pathlib import Path
import struct
import sys

WINDOW, CONSOLE = 2, 3

source, target = map(Path, sys.argv[1:])
data = bytearray(source.read_bytes())
header = struct.unpack_from('<I', data, 60)[0]
field = header + 24 + 68
if data[:2] != b'MZ' or data[header:header + 4] != b'PE\0\0' or \
        struct.unpack_from('<H', data, field)[0] != CONSOLE:
    sys.exit(f'{source} is not a Windows console executable')
struct.pack_into('<H', data, field, WINDOW)
stage = target.with_name(target.name + '.tmp')
stage.write_bytes(data)
stage.replace(target)
