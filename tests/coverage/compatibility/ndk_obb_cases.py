"""Exercise Android expansion-file metadata through real, closed files."""

from struct import pack


def declarations():
    yield '#include <android/obb.h>'
    yield '#include <fcntl.h>'
    yield '#include <unistd.h>'
    yield '''
static AObbInfo *scan(const unsigned char *bytes, size_t size, size_t padding) {
    const char *path = "expansion-check.obb";
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) abort();
    /* A sparse gap before the trailer exercises the footer limit without
       embedding tens of thousands of zero bytes in the benchmark source. */
    size_t body = padding ? size - 8 : size;
    if (write(fd, bytes, body) != (ssize_t)body ||
        (padding && (lseek(fd, padding, SEEK_CUR) < 0 || write(fd, bytes + body, 8) != 8)) ||
        close(fd)) abort();
    AObbInfo *info = AObbScanner_getObbInfo(path);
    if (unlink(path)) abort();
    return info;
}'''


def scan(name=b'org.example', version=7, flags=0, *, prefix=b'', signature=1,
         marker=0x01059983, length=None, size=None, padding=0, truncate=0):
    # Encode independently of the guest reader. All four integer fields and
    # the two trailer words are little-endian. Names have no terminal NUL.
    body = pack('<III8sI', signature, version, flags, b'\x01salt\x00\x02\xff',
                len(name) if length is None else length) + name
    trailer = pack('<II', len(body) + padding if size is None else size, marker)
    blob = prefix + body + trailer
    if truncate:
        blob = blob[:-truncate]
    values = ','.join(map(str, blob))
    return f'unsigned char bytes[] = {{{values}}}; AObbInfo *info = scan(bytes, sizeof bytes, {padding});'


def checks():
    scanner = 'AObbScanner_getObbInfo'
    yield scanner, 'missing file', 'ok = AObbScanner_getObbInfo("expansion-absent.obb") == NULL;'
    for label, args in [
        ('file below 33 bytes', dict(name=b'x', truncate=1)),
        ('truncated trailer', dict(truncate=3)),
        ('wrong marker', dict(marker=0x83990501)),
        ('unsupported signature', dict(signature=2)),
        ('empty package in nonempty footer', dict(length=0)),
        ('name beyond footer', dict(length=12)),
        ('oversized name field', dict(length=0xffffffff)),
        ('footer exceeds file', dict(size=36)),
        ('footer exceeds format limit', dict(padding=32769 - 35)),
        ('short footer after payload', dict(name=b'', prefix=b'payload')),
    ]:
        yield scanner, label, scan(**args) + ' ok = info == NULL; AObbInfo_delete(info);'
    for label, args in [('minimum file', dict(name=b'x')),
                        ('footer after opaque bytes', dict(prefix=b'\0\xffpayload\0\x80')),
                        ('maximum footer', dict(padding=32768 - 35))]:
        yield scanner, label, scan(**args) + ' ok = info != NULL; AObbInfo_delete(info);'
    for name in ('z', 'com.example.app', 'a' * 257):
        yield 'AObbInfo_getPackageName', f'{len(name)} bytes after unlink', scan(name.encode()) + f'''
            ok = info && !strcmp(AObbInfo_getPackageName(info), "{name}");
            AObbInfo_delete(info);'''
    yield 'AObbInfo_getPackageName', 'independent scans of reused path', scan(b'first') + '''
        AObbInfo *prior = info;
        { ''' + scan(b'second') + '''
          ok = prior && info && prior != info && !strcmp(AObbInfo_getPackageName(info), "second");
          AObbInfo_delete(info); }
        ok = ok && !strcmp(AObbInfo_getPackageName(prior), "first");
        AObbInfo_delete(prior);'''
    for version in (0, 1, 0x12345678, 0x7fffffff, 0x80000000, 0xffffffff):
        yield 'AObbInfo_getVersion', f'version {version:#010x}', scan(version=version) + f'''
            ok = info && (uint32_t)AObbInfo_getVersion(info) == {version}U;
            AObbInfo_delete(info);'''
    for flags in (0, 1, 2, 3, 0x80402011):
        yield 'AObbInfo_getFlags', f'flags {flags:#010x}', scan(flags=flags) + f'''
            ok = info && (uint32_t)AObbInfo_getFlags(info) == {flags}U &&
                 (AObbInfo_getFlags(info) & AOBBINFO_OVERLAY) == {flags & 1};
            AObbInfo_delete(info);'''
