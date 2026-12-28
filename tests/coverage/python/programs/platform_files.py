# Covers: stdlib.platform
import platform

print(platform.python_version(), platform.python_version_tuple())
for system, release in [('win32', '10'), ('SunOS', '4.1'), ('SunOS', '5.11'), ('Darwin', '24')]:
    print(platform.system_alias(system, release, 'v'))
for symbols in [b'\x7fELF\x00__libc_init\0', b'\xfflibc_pthread.so.6\x00',
                b'libc.so.6\x00GLIBC_2.9\0GLIBC_2.10\x00GLIBC_2.2.5\x00', b'unrelated']:
    with open('libc.bin', 'wb') as stream:
        stream.write(symbols)
    print(platform.libc_ver('libc.bin', chunksize=7), platform.libc_ver('libc.bin'))
print(sorted(platform._parse_os_release([
    '# vendor\n', 'NAME="Example Linux"\n', "ID='os'\n", 'VERSION_ID=12\n',
    'IGNORED NAME=other\n', 'MONEY="cost \\$2"\n', 'VERSION_ID=13\n'
]).items()))
