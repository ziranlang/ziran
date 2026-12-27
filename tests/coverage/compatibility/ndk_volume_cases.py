"""Check mount statistics without depending on the host's size or filesystem type."""


def declarations():
    yield '#include <sys/statfs.h>'
    yield '#include <sys/statvfs.h>'
    yield '#include <fcntl.h>'
    yield '#include <unistd.h>'


def checks():
    for layout in ('statfs', 'statvfs'):
        for suffix in ('', '64'):
            for by_fd in (False, True):
                kind = layout + suffix
                name = ('f' if by_fd else '') + kind

                def query(key):
                    return f'{name}({key},&out)'

                prepare = f'''
                    struct {kind} out, original;
                    memset(&out,0xa5,sizeof out);
                    memcpy(&original,&out,sizeof out);
                    errno=57;'''
                # Free space can vary even between adjacent reads. Only compare
                # the stable mount attributes with the other access path.
                valid = '''errno==57 && out.f_bsize>0 && out.f_frsize>0 &&
                    out.f_blocks>0 && out.f_bfree<=out.f_blocks && out.f_bavail<=out.f_bfree &&
                    out.f_ffree<=out.f_files && out.f_bsize==base.f_bsize &&
                    out.f_frsize==base.f_frsize && out.f_blocks==base.f_blocks'''
                if layout == 'statfs':
                    valid += ''' && out.f_type && out.f_type==base.f_type && out.f_flags==base.f_flags &&
                        !memcmp(&out.f_fsid,&base.f_fsid,sizeof out.f_fsid) &&
                        out.f_namelen==base.f_namelen && out.f_namelen>=255'''
                else:
                    valid += ''' && out.f_fsid==base.f_fsid && out.f_flag==base.f_flag &&
                        out.f_favail<=out.f_ffree && out.f_namemax==base.f_namemax && out.f_namemax>=255'''

                def success(argument):
                    return f'''
                        struct {layout} base;
                        if ({layout}(".",&base)) return 90;
                        {prepare}
                        ok=!{query(argument)} && {valid};'''

                def failure(argument, error):
                    return prepare + f'''
                        ok={query(argument)}==-1 && errno=={error} && !memcmp(&out,&original,sizeof out);'''

                create = '''
                    int fd=open("volume",O_CREAT|O_RDWR|O_EXCL,0600);
                    if (fd<0 || write(fd,"abc",3)!=3) return 91;'''
                clean = ' if(close(fd) || unlink("volume")) return 92;'
                if by_fd:
                    yield name, 'regular file leaves position intact', create + success('fd') + '''
                        ok=ok && lseek(fd,0,SEEK_CUR)==3;''' + clean
                    yield name, 'unlinked open file', create + '''
                        if(unlink("volume"))return 93;''' + success('fd') + ' if(close(fd))return 94;'
                    yield name, 'directory descriptor', '''
                        int fd=open(".",O_RDONLY|O_DIRECTORY);
                        if(fd<0)return 95;''' + success('fd') + ' if(close(fd))return 96;'
                    yield name, 'alias after closing original', create + '''
                        int alias=dup(fd);
                        if(alias<0 || close(fd))return 99;''' + success('alias') + '''
                        if(close(alias) || unlink("volume"))return 100;'''
                    yield name, 'closed descriptor', create + clean + failure('fd', 'EBADF')
                    yield name, 'negative descriptor', failure('-1', 'EBADF')
                else:
                    yield name, 'working directory', success('"."')
                    yield name, 'regular file', create + success('"volume"') + clean
                    yield name, 'missing path', failure('"absent-volume"', 'ENOENT')
                    yield name, 'empty path', failure('""', 'ENOENT')
                    yield name, 'non-directory component', create + failure('"volume/missing"', 'ENOTDIR') + clean
                    yield name, 'follow symlink then detect dangling link', create + '''
                        if(symlink("volume","volume-link"))return 97;''' + success('"volume-link"') + clean + '''
                        ok=ok && ''' + query('"volume-link"') + '''==-1 && errno==ENOENT;
                        if(unlink("volume-link"))return 98;'''
                    yield name, 'component exceeds NAME_MAX', '''
                        char longname[257];memset(longname,65,256);longname[256]=0;''' + failure('longname', 'ENAMETOOLONG')
                    yield name, 'symlink cycle', '''
                        if(symlink("cycle","cycle"))return 101;''' + failure('"cycle"', 'ELOOP') + '''
                        if(unlink("cycle"))return 102;'''
