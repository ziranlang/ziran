# Covers: stdlib.tarfile.TarInfo stdlib.tarfile.open
# Calls: stdlib.tarfile.TarFile.makefifo stdlib.tarfile.TarFile.makedev
from io import BytesIO
from pathlib import Path
import tarfile

with tarfile.open(fileobj=BytesIO(), mode='w:') as archive:
    pipe = tarfile.TarInfo('pipe')
    pipe.type = tarfile.FIFOTYPE
    target = Path('channel')
    print(archive.makefifo(pipe, target), target.is_fifo())
    try:
        archive.makefifo(pipe, target)
    except FileExistsError as exc:
        print(type(exc).__name__, exc.errno)
    # An absent parent exercises the kernel error without creating a device.
    for kind in (tarfile.CHRTYPE, tarfile.BLKTYPE):
        node = tarfile.TarInfo('node')
        node.type = kind
        node.devmajor, node.devminor = 1, 3
        try:
            archive.makedev(tarinfo=node, targetpath='missing/node')
        except OSError as exc:
            print(type(exc).__name__, exc.errno)
    target.unlink()
