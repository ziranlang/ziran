"""Linux getcpu output pointers, affinity membership and legacy cache handling."""


def declarations():
    yield '#include <sched.h>'
    yield """#ifdef __ANDROID__
    int __getcpu(unsigned *, unsigned *, void *);
    #endif
    static int current_cpu(int want_cpu, int want_node, int cache) {
      unsigned cpu[3]={11,~0U,12}, node[3]={13,~0U,14}, scratch[128];
      unsigned char mask[256];
      if (sched_getaffinity(0,sizeof mask,(cpu_set_t *)mask)) return 0;
      memset(scratch,0xa5,sizeof scratch);
      errno=57;
      if (__getcpu(want_cpu ? &cpu[1] : NULL, want_node ? &node[1] : NULL,
                   cache ? scratch : NULL) || errno!=57) return 0;
      if (cpu[0]!=11 || cpu[2]!=12 || node[0]!=13 || node[2]!=14) return 0;
      if (want_cpu) {
        if (cpu[1]/8>=sizeof mask || !(mask[cpu[1]/8] & (1U<<(cpu[1]%8)))) return 0;
      } else if (cpu[1]!=~0U) return 0;
      if (want_node ? node[1]==~0U : node[1]!=~0U) return 0;
      for (int i=0;i<128;i++) if (scratch[i]!=0xa5a5a5a5U) return 0;
      return 1;
    }"""


def checks():
    for cpu in (0, 1):
        for node in (0, 1):
            for cache in (0, 1):
                yield '__getcpu', f'cpu={cpu} node={node} cache={cache}', f'ok=current_cpu({cpu},{node},{cache});'
