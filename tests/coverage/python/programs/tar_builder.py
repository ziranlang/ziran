# Covers: stdlib.tarfile.TarInfo.create_pax_global_header
# Calls: stdlib.tarfile.TarInfo.create_ustar_header stdlib.tarfile.TarInfo.create_gnu_header stdlib.tarfile.TarInfo.create_pax_header
import tarfile as tar
import binascii

for name in ('folder/data', 'prefix/' + 'x' * 97, 'y' * 130, 'café'):
    member = tar.TarInfo(name)
    member.mode, member.uid, member.mtime = 0o100644, 123, 456
    for fmt in (tar.GNU_FORMAT, tar.USTAR_FORMAT, tar.PAX_FORMAT):
        info = member.get_info()
        print(info['mode'])
        try:
            if fmt == tar.USTAR_FORMAT:
                result = member.create_ustar_header(info, 'utf-8', 'strict')
            elif fmt == tar.GNU_FORMAT:
                result = member.create_gnu_header(info, 'utf-8', 'strict')
            else:
                result = member.create_pax_header(info, 'utf-8')
            print(len(result), binascii.crc32(result), result == member.tobuf(fmt))
            print(info['magic'], info.get('prefix'), info['name'])
        except ValueError as error:
            print(str(error))
for attrs in ({}, {'comment': 'hello'}, {'author': 'Zoë', 'mtime': '133.21'}):
    block = tar.TarInfo.create_pax_global_header(attrs)
    print(len(block), binascii.crc32(block), block[512:550])
