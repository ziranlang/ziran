"""Check names, write boundaries and machine-dependent quantities without fixtures."""


def declarations():
    yield '#include <unistd.h>'
    yield '#include <sys/utsname.h>'
    yield '#include <sys/sysinfo.h>'
    yield '''static int name_check(int domain, int mode) {
      struct utsname u;
      if (uname(&u)) return 0;
      const char *s = domain ? u.domainname : u.nodename;
      size_t n = strlen(s);
      size_t cap = mode < 0 ? 0 : mode == 3 ? 96 : n + mode;
      char out[100], expected[100];
      memset(out, '!', sizeof out);
      memset(expected, '!', sizeof expected);
      errno = 57;
      int rc = domain ? getdomainname(out, cap) : gethostname(out, cap);
      if (cap <= n) {
        if (rc != -1 || errno != (domain ? EINVAL : ENAMETOOLONG)) return 0;
      } else {
        if (rc || errno != 57) return 0;
        if (domain) memset(expected, 0, cap);
        memcpy(expected, s, n + 1);
      }
      return !memcmp(out, expected, sizeof out);
    }'''
    yield '''static int load_check(int count) {
      double samples[6] = {-1,-1,-1,-1,-1,-1};
      struct sysinfo a, b;
      if (sysinfo(&a)) return 0;
      errno = 57;
      int got = getloadavg(samples, count);
      if (got != (count < 0 ? -1 : count < 3 ? count : 3) || errno != 57 || sysinfo(&b)) return 0;
      for (int i = 0; i < 6; i++) {
        if (i >= got) {
          if (samples[i] != -1) return 0;
        } else {
          double scaled = samples[i] * (1UL << SI_LOAD_SHIFT);
          if (scaled != a.loads[i] && scaled != b.loads[i]) return 0;
        }
      }
      return 1;
    }'''


def checks():
    yield 'uname', 'six bounded fields and Linux identity', '''
        struct utsname u;
        memset(&u, 0x5b, sizeof u);
        errno=57;
        ok=!uname(&u) && errno==57 && !strcmp(u.sysname,"Linux") && u.release[0] && u.machine[0] &&
           u.version[0] && !u.sysname[64] && !u.release[64] && !u.machine[64] && !u.version[64] &&
           !u.nodename[64] && !u.domainname[64];'''
    yield 'uname', 'repeat on differently initialized storage', '''
        struct utsname a,b;
        memset(&a,0x41,sizeof a); memset(&b,0x42,sizeof b);
        ok=!uname(&a) && !uname(&b) && !memcmp(&a,&b,sizeof a);'''
    for domain, name in enumerate(('gethostname', 'getdomainname')):
        for mode, label in enumerate(('zero', 'no terminator', 'exact fit', 'one spare byte', 'large'), -1):
            yield name, label, f'ok=name_check({domain},{mode});'
    yield 'sysinfo', 'uptime, processes, RAM, swap and memory units', '''
        struct sysinfo a,b;
        errno=57;
        ok=!sysinfo(&a) && !sysinfo(&b) && errno==57 && a.uptime>=0 && b.uptime>=a.uptime &&
           a.procs && a.mem_unit && !(a.mem_unit & (a.mem_unit-1)) && a.totalram &&
           a.totalram==b.totalram && a.mem_unit==b.mem_unit && a.freeram<=a.totalram &&
           a.bufferram<=a.totalram && a.sharedram<=a.totalram && a.freeswap<=a.totalswap &&
           a.freehigh<=a.totalhigh && a.totalhigh<=a.totalram;'''
    for count in range(-2, 6):
        yield 'getloadavg', f'{count} requested, scaled loads and bounds', f'ok=load_check({count});'
    yield 'getpagesize', 'power of two and both sysconf aliases', '''
        errno=57; int p=getpagesize();
        ok=errno==57 && p>=4096 && !(p&(p-1)) && p==sysconf(_SC_PAGESIZE) && p==sysconf(_SC_PAGE_SIZE);'''
    # Initial Bionic CPU discovery may set errno on success. Check both
    # results, then check errno on the repeated call.
    for name, selector in [('get_nprocs_conf', 'CONF'), ('get_nprocs', 'ONLN')]:
        yield name, 'configured and online CPU relationship', f'''
            int first={name}(); errno=57; int n={name}();
            ok=first==n && errno==57 && n>0 && n==sysconf(_SC_NPROCESSORS_{selector}) && get_nprocs()<=get_nprocs_conf();'''
    yield 'get_phys_pages', 'convert sysinfo units to pages without 32-bit overflow', '''
        struct sysinfo i;
        errno=57; long pages=get_phys_pages();
        ok=errno==57 && pages>0 && !sysinfo(&i) &&
           (unsigned long long)pages==((unsigned long long)i.totalram*i.mem_unit)/getpagesize();'''
    yield 'get_avphys_pages', 'free and buffered pages within live memory bounds', '''
        struct sysinfo i;
        if (!sysinfo(&i)) {
          errno=57; long pages=get_avphys_pages();
          long estimate=(long)(((unsigned long long)i.freeram+i.bufferram)*i.mem_unit/getpagesize());
          long tolerance=get_phys_pages()/100;
          ok=errno==57 && pages>=0 && pages<=get_phys_pages() &&
             pages>=estimate-tolerance && pages<=estimate+tolerance;
        }'''
