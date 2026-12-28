# Covers: stdlib.tarfile.open stdlib.tarfile.TarInfo
# Calls: stdlib.tarfile.TarFile.chown stdlib.tarfile.TarFile.extract stdlib.tarfile.TarFile.extractall
from io import BytesIO
from pathlib import Path
import tarfile

buf = BytesIO()
with tarfile.open(fileobj=buf, mode='w:gz') as writer:
    for name in ('docs', 'docs/sub', 'docs/sub/α', 'omit', 'extra/missing/data'):
        member = tarfile.TarInfo(name)
        member.mtime = 123456789
        if name in ('docs', 'docs/sub'):
            member.type = tarfile.DIRTYPE
            member.mode = 0o751
            writer.addfile(member)
        else:
            member.mode = 0o6754
            member.size = 4
            writer.addfile(member, BytesIO(b'\xffA\x00B'))


def choose(member, root):
    print(member.name, root, (root / member.name).exists())
    if member.name == 'omit':
        return None
    if member.isfile():
        return member.replace(name=member.name + '.bin', mode=0o640)
    return member


buf.seek(0)
with tarfile.open(fileobj=buf) as archive:
    root = Path('out')
    print(archive.extractall(root, members=archive.getmembers()[:4], filter=choose, numeric_owner=True))
    for name in ('docs', 'docs/sub', 'docs/sub/α.bin'):
        path = root / name
        print(name, path.is_dir(), oct(path.stat().st_mode & 0o777), int(path.stat().st_mtime))
    print((root / 'docs/sub/α.bin').read_bytes(), (root / 'omit').exists(), (root / 'extra').exists())
    print(archive.extract('extra/missing/data', root, filter='data'))
    p = root / 'extra/missing/data'
    print(p.read_bytes(), oct(p.stat().st_mode & 0o7777))
    record = archive.getmember('extra/missing/data').replace(uid=None, gid=None)
    print(archive.chown(record, p, numeric_owner=True), p.read_bytes())
    p.chmod(0o600)
    print(archive.extract(member=archive.getmember('extra/missing/data'), path=root, set_attrs=False, filter='tar'))
    print(oct(p.stat().st_mode & 0o7777), archive.getnames())
