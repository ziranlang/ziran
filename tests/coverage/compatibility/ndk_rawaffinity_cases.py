"""Compare the kernel prefix with the public wrapper's zero-padded CPU set."""


def declarations():
    yield '#include <sched.h>'
    yield '#include <unistd.h>'
    yield """#ifdef __ANDROID__
    int __sched_getaffinity(pid_t, size_t, cpu_set_t *);
    #endif
    static int raw_mask(pid_t pid, size_t size, int error) {
      unsigned char raw[272], padded[272];
      memset(raw,0xa5,sizeof raw); memset(padded,0x5a,sizeof padded);
      errno=57;
      int n=__sched_getaffinity(pid,size,(cpu_set_t *)raw);
      if (error) {
        if (n!=-1 || errno!=error) return 0;
        for (int i=0;i<272;i++) if (raw[i]!=0xa5) return 0;
        return 1;
      }
      if (n<=0 || n>size || errno!=57) return 0;
      if (sched_getaffinity(pid,size,(cpu_set_t *)padded) || errno!=57 || memcmp(raw,padded,n)) return 0;
      int cpu=sched_getcpu();
      if (cpu<0 || cpu/8>=n || !(raw[cpu/8] & (1U<<(cpu%8)))) return 0;
      for (int i=n;i<272;i++) if (raw[i]!=0xa5 || padded[i]!=(i<size ? 0 : 0x5a)) return 0;
      return 1;
    }"""


def checks():
    name = '__sched_getaffinity'
    for pid in ('0', 'getpid()', 'gettid()'):
        for size in (128, 256):
            yield name, f'{pid} size {size} and guards', f'ok=raw_mask({pid},{size},0);'
    for pid, size, error in [('-1', 128, 'ESRCH'), ('100000000', 128, 'ESRCH'),
                             ('0', 0, 'EINVAL'), ('0', 1, 'EINVAL'), ('0', 127, 'EINVAL')]:
        yield name, f'{pid} size {size} leaves bytes intact', f'ok=raw_mask({pid},{size},{error});'
    for size, error in [(128, 'EFAULT'), (0, 'EINVAL')]:
        yield name, f'null output size {size}', f'errno=57; ok=__sched_getaffinity(0,{size},NULL)==-1 && errno=={error};'
    yield name, 'exact kernel length and one byte short', """
        unsigned char buf[256];
        int n=__sched_getaffinity(0,sizeof buf,(cpu_set_t *)buf);
        ok=n>0 && n<=256 && raw_mask(0,n,0) && raw_mask(0,n-1,EINVAL);"""
