"""Policy-specific Android scheduling priority ranges."""


def declarations():
    yield '#include <sched.h>'


def checks():
    for op, realtime in [('sched_get_priority_min', 1), ('sched_get_priority_max', 99)]:
        for policy, value in [('SCHED_OTHER', 0), ('SCHED_FIFO', realtime), ('SCHED_RR', realtime),
                              ('SCHED_BATCH', 0), ('SCHED_IDLE', 0), ('SCHED_DEADLINE', 0),
                              ('-1', -1), ('4', -1), ('8', -1), ('0x40000001', -1), ('0x7fffffff', -1)]:
            error = 'EINVAL' if value < 0 else '57'
            yield op, policy, f'errno=57; ok={op}({policy})=={value} && errno=={error};'
