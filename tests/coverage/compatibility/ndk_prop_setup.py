"""Create the static Bionic property area only inside an isolated test root."""


def declarations():
    yield '#include <sys/system_properties.h>'
    yield '#include <time.h>'
    yield '''
#ifdef __BIONIC__
#include <sys/stat.h>
#include <unistd.h>
#include <sched.h>
/* Only the private namespace maps the invoking user to zero. Bionic
 * requires property_info to be owned by uid and gid zero. No Android
 * property service, device file or host property is used. */
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <stddef.h>
static int put(const char *path,const void *data,size_t len,int flags){
 int fd=open(path,O_WRONLY|flags,0600);
 if(fd<0)return -1;
 ssize_t n=write(fd,data,len);
 int status=close(fd);
 return n==(ssize_t)len ? status:-1;
}
static int boot(void) {
 uid_t uid=getuid();gid_t gid=getgid();char line[80];
 if(unshare(CLONE_NEWUSER))return 80;
 int n=snprintf(line,sizeof line,"0 %u 1",uid);
 if(put("/proc/self/uid_map",line,n,0))return 81;
 if(put("/proc/self/setgroups","deny",4,0))return 82;
 n=snprintf(line,sizeof line,"0 %u 1",gid);
 if(put("/proc/self/gid_map",line,n,0))return 83;
 if(getuid()||getgid()||chroot(".")||chdir("/"))return 84;
 if(mkdir("dev",0700)||mkdir(PROP_DIRNAME,0700))return 85;
 /* A single default string context. The offsets follow AOSP system/core
  * property_service/libpropertyinfoparser, PropertyInfoAreaHeader v1. */
 struct info {
  uint32_t header[6],contexts[2],types[2],root[7],entry[4];
  char context[36],type[8],empty[4];
 } info={
  {1,1,sizeof(struct info),offsetof(struct info,contexts),offsetof(struct info,types),offsetof(struct info,root)},
  {1,offsetof(struct info,context)},{1,offsetof(struct info,type)},
  {offsetof(struct info,entry),0,0,0,0,0,0},{offsetof(struct info,empty),0,0,0},
  "u:object_r:default_prop:s0","string",""
 };
 if(put(PROP_DIRNAME "/property_info",&info,sizeof info,O_CREAT|O_EXCL))return 86;
 return 0;
}
#endif
static int cleanup(void) {
#ifdef __BIONIC__
    if(unlink(PROP_DIRNAME "/properties_serial") ||
       unlink(PROP_DIRNAME "/u:object_r:default_prop:s0") ||
       unlink(PROP_DIRNAME "/property_info") || rmdir(PROP_DIRNAME) || rmdir("dev"))return 89;
#endif
    return 0;
}
static const char *keys[]={"test.sample","test.b","test.c.d","aa.bb","test","ro.ndk.long",
                           "ndk.empty","test.z","this.is.a.long.test.name.that.contains.some.segments"};
static char large[155],limit[PROP_VALUE_MAX];
static const char *values[]={"alpha","two","leaf","branch","root",large,"",limit,"long key"};
static const prop_info *items[9];
static int prepare(void){
#ifdef __BIONIC__
    if(boot())return 1;
#endif
    /* Linux can deny the SELinux labels even after Bionic creates and
     * maps both files. Require a fresh area and every real insertion.
     * The init helper is not measured. */
    __system_property_area_init();
    if(__system_property_area_serial()!=0)return 2;
    memset(large,'X',sizeof large-1);
    memset(limit,'Y',sizeof limit-1);
    for(unsigned i=0;i<9;i++){
        if(__system_property_add(keys[i],strlen(keys[i]),values[i],strlen(values[i])))return 3;
        items[i]=__system_property_find(keys[i]);
        if(!items[i] || __system_property_area_serial()!=i+1)return 4;
    }
    return 0;
}'''
