# Covers: stdlib.tarfile.TarInfo stdlib.tarfile.open
# Calls: stdlib.tarfile.TarFile.extract stdlib.tarfile.TarFile.makelink stdlib.tarfile.TarFile.makelink_with_filter stdlib.tarfile.TarFile.extractall
from io import BytesIO
from pathlib import Path
import tarfile

buf = BytesIO()
with tarfile.open(fileobj=buf, mode='w:') as writer:
    for name, kind, link in [('data', tarfile.REGTYPE, ''), ('hard', tarfile.LNKTYPE, 'data'),
                             ('dir/sym', tarfile.SYMTYPE, '../data')]:
        member = tarfile.TarInfo(name)
        member.type, member.linkname = kind, link
        if member.isfile():
            member.size = 4
        writer.addfile(member, BytesIO(b'data'))

buf.seek(0)
with tarfile.open(fileobj=buf) as archive:
    root = Path('tree')
    print(archive.extractall(root, filter='data'))
    hard = root / 'hard'
    sym = root / 'dir/sym'
    print(hard.is_symlink(), hard.samefile(root / 'data'), sym.is_symlink(), sym.readlink())
    hard.write_bytes(b'changed')
    print(sym.read_bytes())
    link = archive.getmember('dir/sym')
    other = root / 'dir/other'
    other.write_bytes(b'old')
    print(archive.makelink(link, other), other.is_symlink(), other.read_bytes())
    other.unlink()
    other.symlink_to('absent')
    print(archive.makelink_with_filter(tarinfo=link, targetpath=other, filter_function=tarfile.data_filter, extraction_root=root))
    print(other.readlink(), other.read_bytes())

    # With only a hard link selected, the archived data comes from the earlier member.
    events = []

    def check(member, path):
        events.append((member.name, member.islnk()))
        return tarfile.data_filter(member, path)

    print(archive.extract('hard', 'single', filter=check))
    print(events, Path('single/hard').read_bytes(), Path('single/data').exists())

    def reject_source(member, path):
        if member.name == 'data':
            raise tarfile.FilterError('blocked')
        return member

    try:
        archive.extract('hard', 'blocked', filter=reject_source)
    except tarfile.LinkFallbackError as exc:
        print(type(exc).__name__, type(exc.__cause__).__name__, Path('blocked/hard').exists())
