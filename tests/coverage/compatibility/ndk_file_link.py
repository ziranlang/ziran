"""Check shared image state across C translation units without awarding API credit."""

from pathlib import Path
import tempfile

import ndk_behavior as behavior


# Start with time.h to exercise math and floating-point traps before stdio.
HEADERS = ('time.h', 'stdlib.h', 'android/fdsan.h', 'sys/xattr.h', 'signal.h', 'unistd.h', 'sys/stat.h', 'zlib.h',
           'sys/file.h', 'sys/uio.h', 'sys/un.h', 'sys/socket.h', 'sys/mman.h', 'error.h', 'err.h', 'pwd.h', 'grp.h', 'netdb.h')
COMMON = '''#include <zx.h>
/* Application identifiers must not collide with the zip implementation. */
typedef struct { int a; } Output;
typedef unsigned Writer;
static int adler(void) { return 1; }
static int output(void) { return 9; }
static int append(int a,int b) { return a+b; }
const z_crc_t *shared_table;
gzFile shared_gz;
int shared_fd, shared_pipe[2];
int shared_memory, local_server;
struct sockaddr_un server_address;
socklen_t address_bytes;
FILE *shared_stream, *memory_stream;
int stream_id;
char *growing;
char ***shared_environment;
size_t length;
'''
FIRST = '''
    char *argv[]={"app","-abvalue",NULL};
    if (optind!=1 || opterr!=1 || optopt!=63 || getopt(2,argv,"ab:")!='a') return zxv_number(-1);
    setservent(1);
    if (!getservent()) return zxv_number(-45);
    error_message_count=13;
    error_one_per_line=1;
    if(freopen("diag","w+b",stderr)!=stderr || remove("diag"))return zxv_number(-47);
    setprogname("test");
    error_at_line(0,0,"p",2,"one");
    if (setenv("TZ","NPT-5:45",1)) return zxv_number(-49);
    tzset();
    setpwent();
    setgrent();
    if (!getpwent() || !getgrent() || !getgrent()) return zxv_number(-43);
    shared_memory=memfd_create("shared",MFD_ALLOW_SEALING);
    if (shared_memory<0 || write(shared_memory,"bit",3)!=3 ||
        fcntl(shared_memory,F_ADD_SEALS,F_SEAL_WRITE)) return zxv_number(-38);
    local_server=socket(AF_UNIX,SOCK_STREAM|SOCK_NONBLOCK,0);
    server_address.sun_family=AF_UNIX;
    address_bytes=sizeof server_address;
    if (local_server<0 || bind(local_server,(struct sockaddr *)&server_address,sizeof(sa_family_t)) ||
        getsockname(local_server,(struct sockaddr *)&server_address,&address_bytes) ||
        listen(local_server,1)) return zxv_number(-39);
    shared_stream=tmpfile();
    memory_stream=open_memstream(&growing,&length);
    if (!shared_stream || !memory_stream) return zxv_number(-31);
    stream_id=fileno(shared_stream);
    if (stream_id<3 || fputs("bytes",memory_stream)<0 || dprintf(stream_id,"abc")!=3) return zxv_number(-32);
    if (setenv("ZX_SHARED","shared",1)) return zxv_number(-36);
    shared_environment = &environ;
    setprogname("dir/app");
    opterr=0;
    if (mkdir("base",0700) || chdir("base")) return zxv_number(-2);
    FILE *f=fopen("data","w");
    if (!f || fputs("shared",f)<0 || fclose(f)) return zxv_number(-3);
    if (sighold(SIGUSR1) || signal(SIGUSR1,SIG_IGN)==SIG_ERR || raise(SIGUSR1)) return zxv_number(-4);
    sigset64_t raw;
    if (__rt_sigprocmask(0,NULL,&raw,sizeof raw) || sigismember64(&raw,32)!=1 ||
        sigdelset64(&raw,32) || sigaddset64(&raw,33) ||
        __rt_sigprocmask(SIG_SETMASK,&raw,NULL,sizeof raw)) return zxv_number(-60);
    shared_fd=open("data",O_RDWR);
    if (shared_fd<3 || lseek(shared_fd,2,SEEK_SET)!=2) return zxv_number(-5);
    if (flock(shared_fd,LOCK_EX) || lockf(shared_fd,F_LOCK,0) || pipe(shared_pipe) ||
        splice(shared_fd,NULL,shared_pipe[1],NULL,2,0)!=2 || lseek(shared_fd,2,SEEK_SET)!=2) {
        return zxv_number(-34);
    }
    if (fsetxattr(shared_fd,"user.test","ok",2,XATTR_CREATE)) return zxv_number(-19);
    if (fallocate(shared_fd,FALLOC_FL_KEEP_SIZE,64,16)) return zxv_number(-17);
    android_fdsan_set_error_level(ANDROID_FDSAN_ERROR_LEVEL_WARN_ALWAYS);
    android_fdsan_exchange_owner_tag(shared_fd,0,0x010000000000002aULL);
    umask(0027);
    shared_table=get_crc_table();
    shared_gz=gzopen("packed","wb");
    if (!shared_gz || gzputs(shared_gz,"one")!=3) return zxv_number(-6);
    return zxv_number(adler());
'''
SECOND = '''
    char *argv[]={"app","-abvalue",NULL};
    if (opterr || getopt(2,argv,"ab:")!='b' || optind!=2 || !optarg || strcmp(optarg,"value")) {
        return zxv_number(-7);
    }
    struct servent *service=getservent();
    if (!service || strcmp(service->s_name,"echo") || service->s_port!=htons(7)) return zxv_number(-46);
    endservent();
    error_at_line(0,0,"p",2,"skip");
    if(error_message_count!=14 || !error_one_per_line)return zxv_number(-48);
    error_one_per_line=0;
    time_t epoch=0;
    struct tm *local=localtime(&epoch);
    if (!local || local->tm_gmtoff!=20700 || timezone!=-20700 || daylight ||
        strcmp(tzname[0],"NPT")) return zxv_number(-50);
    struct passwd *user=getpwent();
    struct group *group=getgrent();
    if (!user || strcmp(user->pw_name,"daemon") || !group || strcmp(group->gr_name,"bin")) {
        return zxv_number(-44);
    }
    endpwent();
    endgrent();
    char bytes[4];
    if (fcntl(shared_memory,F_GET_SEALS)!=F_SEAL_WRITE || write(shared_memory,"!",1)!=-1 ||
        errno!=EPERM || pread(shared_memory,bytes,3,0)!=3 || memcmp(bytes,"bit",3) ||
        close(shared_memory)) return zxv_number(-40);
    int client=socket(AF_UNIX,SOCK_STREAM,0);
    if (client<0 || connect(client,(struct sockaddr *)&server_address,address_bytes) ||
        send(client,bytes,3,0)!=3) return zxv_number(-41);
    int peer=accept(local_server,NULL,NULL);
    if (peer<0 || recv(peer,bytes,4,0)!=3 || memcmp(bytes,"bit",3) ||
        close(peer) || close(client) || close(local_server)) return zxv_number(-42);
    if (fileno(shared_stream)!=stream_id || fseek(shared_stream,0,SEEK_SET) || fgetc(shared_stream)!='a' ||
        fclose(shared_stream) || fflush(NULL) || length!=5 || strcmp(growing,"bytes") || fclose(memory_stream)) {
        return zxv_number(-33);
    }
    free(growing);
    if (shared_environment != &environ || *shared_environment != environ) return zxv_number(-52);
    if (!getprogname() || strcmp(getprogname(),"app") || !getenv("ZX_SHARED") ||
        strcmp(getenv("ZX_SHARED"),"shared") || unsetenv("ZX_SHARED") || getenv("ZX_SHARED")) {
        return zxv_number(-37);
    }
    for (char **p = *shared_environment; p && *p; ++p) {
        if (!strncmp(*p,"ZX_SHARED=",10)) return zxv_number(-53);
    }
    struct stat s;
    char buf[64];
    if (!getcwd(buf,sizeof buf) || strcmp(buf,"/base")) return zxv_number(-8);
    if (stat("data",&s) || s.st_size!=6 || umask(0022)!=0027) return zxv_number(-9);
    sigset64_t raw;
    if (__rt_sigprocmask(0,NULL,&raw,sizeof raw) || sigismember64(&raw,32)!=0 ||
        sigismember64(&raw,33)!=1 || sigismember64(&raw,SIGUSR1)!=1) return zxv_number(-61);
    sigset_t p;
    if (sigpending(&p) || !sigismember(&p,SIGUSR1) || sigrelse(SIGUSR1)) return zxv_number(-10);
    if (signal(SIGUSR1,SIG_DFL)!=SIG_IGN) return zxv_number(-11);
    int other=open("data",O_RDWR);
    if (other<0 || flock(other,LOCK_SH|LOCK_NB)!=-1 || errno!=EWOULDBLOCK || !__c_ranges ||
        close(other) || __c_ranges || read(shared_pipe[0],buf,2)!=2 || memcmp(buf,"ar",2) ||
        close(shared_pipe[0]) || close(shared_pipe[1])) return zxv_number(-35);
    if (getxattr("data","user.test",buf,2)!=2 || memcmp(buf,"ok",2)) return zxv_number(-20);
    if (android_fdsan_get_error_level()!=ANDROID_FDSAN_ERROR_LEVEL_WARN_ALWAYS ||
        android_fdsan_get_owner_tag(shared_fd)!=0x010000000000002aULL) return zxv_number(-18);
    if (read(shared_fd,buf,4)!=4 || memcmp(buf,"ared",4) ||
        android_fdsan_close_with_tag(shared_fd,0x010000000000002aULL)) return zxv_number(-12);
    if (get_crc_table()!=shared_table) return zxv_number(-13);
    if (gzputs(shared_gz,"two")!=3 || gzclose(shared_gz)) return zxv_number(-14);
    gzFile f=gzopen("packed","rb");
    if (!f || gzread(f,buf,sizeof buf)!=6 || memcmp(buf,"onetwo",6) || gzclose(f)) return zxv_number(-15);
    if (unlink("packed") || unlink("data") || chdir("..") || rmdir("base")) return zxv_number(-16);
    return zxv_number(append(output(),-7));
'''


def unit(name, headers, body):
    includes = '\n'.join(f'#include <{h}>' for h in headers)
    return f'''#define _GNU_SOURCE 1
{includes}
{COMMON}
static Value {name}(Value args) {{
{body}}}
static void zx_module_init(void) {{
    zxv_export("{name}",zxv_callback({name}));
}}
'''


def main():
    with tempfile.TemporaryDirectory(prefix='ndk-link-') as directory:
        work = Path(directory)
        (work / 'first.c').write_text(unit('first', HEADERS, FIRST))
        (work / 'second.c').write_text(unit('second', reversed(HEADERS), SECOND))
        entry, image, binary = work / 'main.mjs', work / 'calls.zx', work / 'calls'
        entry.write_text('''import {print} from "ziran";
import {first} from "./first.c";
import {second} from "./second.c";
export function main() {
    print(first());
    print(second());
}
''')
        behavior.command(behavior.COMPILER, 'build', entry, '-o', image)
        behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', binary)
        for command in ([behavior.RUNNER, image], [binary]):
            actual = behavior.command(*command).split()
            if actual != ['1', '2']:
                raise ValueError(f'{command[0].name} returned {actual}')
            print(command[0].name, 'shared file, seal, socket, timezone, diagnostic, account, service, pipe, lock, stream, environment, signal, option and compression state passed')


if __name__ == '__main__':
    main()
