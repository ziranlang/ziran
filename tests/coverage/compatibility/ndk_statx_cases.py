"""Check inode identity, masks, timestamps, descriptor lookup and rejected flags."""

from ndk_owner_cases import END, START


def declarations():
    return ()


def checks():
    for flag in ('0', 'AT_NO_AUTOMOUNT', 'AT_STATX_FORCE_SYNC', 'AT_STATX_DONT_SYNC'):
        yield 'statx', 'follow link with ' + flag, START + f'''
            if(fstat(fd,&st))return 102;
            errno=45;
            ok=!statx(dir,"link",{flag},STATX_BASIC_STATS,&info) && errno==45 &&
               (info.stx_mask&STATX_BASIC_STATS)==STATX_BASIC_STATS && S_ISREG(info.stx_mode) &&
               info.stx_mode==st.st_mode && info.stx_ino==st.st_ino && info.stx_size==5 &&
               info.stx_uid==geteuid() && info.stx_gid==getegid() && info.stx_nlink==1 &&
               info.stx_blksize>0 && info.stx_blocks>0 && info.stx_rdev_major==0 && info.stx_rdev_minor==0;''' + END
    for mask in ('0', 'STATX_TYPE|STATX_SIZE', 'STATX_ALL', '0x40000000U|STATX_INO'):
        yield 'statx', 'link itself, mask ' + mask, START + f'''
            ok=!lstat("files/link",&st) && !statx(dir,"link",AT_SYMLINK_NOFOLLOW,{mask},&info) &&
               S_ISLNK(info.stx_mode) && info.stx_ino==st.st_ino && info.stx_size==4 &&
               (info.stx_mask&(STATX_TYPE|STATX_SIZE|STATX_INO))==(STATX_TYPE|STATX_SIZE|STATX_INO);''' + END
    yield 'statx', 'retained file and exact timestamps', START + '''
        struct timespec ts[2]={{123456789,987654321},{987654321,123456789}};
        if(futimens(fd,ts) || unlink("files/data"))return 103;
        ok=!statx(fd,"",AT_EMPTY_PATH,STATX_BASIC_STATS,&info) && !info.stx_nlink && info.stx_size==5 &&
           info.stx_atime.tv_sec==123456789 && info.stx_atime.tv_nsec==987654321 &&
           info.stx_mtime.tv_sec==987654321 && info.stx_mtime.tv_nsec==123456789 &&
           info.stx_ctime.tv_sec>0 && info.stx_ctime.tv_nsec<1000000000;
        if(close(fd) || close(dir) || unlink("files/link") || rmdir("files"))return 104;'''
    yield 'statx', 'directory after rename', START + '''
        if(rename("files","other"))return 105;
        ok=!statx(dir,"",AT_EMPTY_PATH,STATX_TYPE|STATX_INO,&info) && S_ISDIR(info.stx_mode) &&
           !stat("other",&st) && info.stx_ino==st.st_ino && !statx(dir,"data",0,STATX_SIZE,&info) && info.stx_size==5;
        if(rename("other","files"))return 106;''' + END
    for path, flags, mask, error in (
            ('dir,"data"', 'AT_STATX_SYNC_TYPE', '0', 'EINVAL'), ('dir,"data"', 'AT_REMOVEDIR', '0', 'EINVAL'),
            ('dir,"data"', '0', '0x80000000U', 'EINVAL'), ('dir,"absent"', '0', '0', 'ENOENT'),
            ('-1,"data"', '0', '0', 'EBADF'), ('fd,"nested"', '0', '0', 'ENOTDIR'), ('dir,""', '0', '0', 'ENOENT')):
        yield 'statx', f'reject {path} {flags} {mask}', START + f'''
            memset(&info,0x59,sizeof info); struct statx before; memcpy(&before,&info,sizeof info);
            ok=statx({path},{flags},{mask},&info)==-1 && errno=={error} && !memcmp(&before,&info,sizeof info);''' + END
