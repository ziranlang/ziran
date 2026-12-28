# Covers: stdlib.tarfile.TarFile.OPEN_METH stdlib.tarfile
import io
import tarfile

for key, method in sorted(tarfile.TarFile.OPEN_METH.items()):
    handler = getattr(tarfile.TarFile, method)
    buf = io.BytesIO()
    with handler(None, 'w', buf) as dst:
        dst.addfile(tarfile.TarInfo(key))
    buf.seek(0)
    with handler(None, 'r', buf) as src:
        print(key, method, src.getnames(), buf.closed)
    print(buf.closed)
