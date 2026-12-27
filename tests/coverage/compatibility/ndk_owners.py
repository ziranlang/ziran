"""Descriptor metadata and resolver diagnostics with no host descriptor or DNS access."""


def declarations():
    yield '#include <netdb.h>'
    yield '#include <android/fdsan.h>'


def checks():
    for owner, value, tag in [('FILE', '0xab0000000000002a', '0x010000000000002a'),
                              ('GENERIC_FF', '0', '0'),
                              ('GENERIC_FF', '0xab00000000000000', '0xff00000000000000'),
                              ('PARCEL', '0xffffffffffffffff', '0x0effffffffffffff')]:
        yield 'android_fdsan_create_owner_tag', owner + ', ' + value, (
            f'ok = android_fdsan_create_owner_tag(ANDROID_FDSAN_OWNER_TYPE_{owner},{value}ULL)=={tag}ULL;')
    for tag, value in [('0x7f0000000000002a', '42'), ('0x0180000000000001', '0xff80000000000001'),
                       ('0xff7fffffffffffff', '0x007fffffffffffff')]:
        yield 'android_fdsan_get_tag_value', tag, f'ok = android_fdsan_get_tag_value({tag}ULL)=={value}ULL;'
    names = ['native object of unknown type', 'FILE*', 'DIR*', 'unique_fd', 'sqlite', 'FileInputStream',
             'FileOutputStream', 'RandomAccessFile', 'ParcelFileDescriptor', 'ART FdFile', 'DatagramSocketImpl',
             'SocketImpl', 'ZipArchive', 'native_handle_t', 'Parcel']
    for number, name in [*enumerate(names), (85, names[0]), (255, 'Java object of unknown type')]:
        yield 'android_fdsan_get_tag_type', f'owner {number}', (
            f'ok = !strcmp(android_fdsan_get_tag_type(0x{number:02x}0000000000002aULL),"{name}");')
    for key, message in [('-25', 'Resolver internal error'), ('NETDB_INTERNAL', 'Resolver internal error'),
                         ('0', 'Resolver Error 0 (no error)'),
                         ('HOST_NOT_FOUND', 'Unknown host'), ('TRY_AGAIN', 'Host name lookup failure'),
                         ('NO_RECOVERY', 'Unknown server error'), ('NO_DATA', 'No address associated with name'),
                         ('99', 'Unknown resolver error')]:
        yield 'hstrerror', key, f'ok = !strcmp(hstrerror({key}),"{message}");'
    for key, message in [('-1', 'Unknown error'), ('0', 'Success'), ('EAI_MEMORY', 'Memory allocation failure'),
                         ('EAI_AGAIN', 'Temporary failure in name resolution'), ('EAI_SYSTEM', 'System error returned in errno'),
                         ('EAI_OVERFLOW', 'Argument buffer overflow'), ('EAI_MAX', 'Unknown error')]:
        yield 'gai_strerror', key, f'ok = !strcmp(gai_strerror({key}),"{message}");'
