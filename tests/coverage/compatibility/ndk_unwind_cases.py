"""Compare unwind context fields with live C frames and cleanup callbacks."""


def declarations():
    yield '#include <stdint.h>'
    yield r'''
    /* Preserve the ARM header accessor under a distinct name so it cannot
       satisfy the call to the exported _Unwind_GetIP in this object. */
    #ifdef __arm__
    #define _Unwind_GetIP header_ip
    #endif
    #include <unwind.h>
    #ifdef __arm__
    #undef _Unwind_GetIP
    extern _Unwind_Word _Unwind_GetIP(struct _Unwind_Context *);
    #endif
    struct trace {
        int limit, count, valid;
        uintptr_t ip[12], cfa[12], region[12];
        int before[12];
        void *lsda[12];
    };
    static _Unwind_Reason_Code visit(struct _Unwind_Context *ctx, void *arg) {
        struct trace *t = arg;
        if (t->count >= t->limit) {
            t->valid = 0;
            return _URC_NORMAL_STOP;
        }
        int i = t->count++;
        t->ip[i] = _Unwind_GetIP(ctx);
        #ifdef __arm__
        if (t->ip[i] != header_ip(ctx)) t->valid = 0;
        #endif
        t->before[i] = -1;
        if (!t->ip[i] || t->ip[i] != _Unwind_GetIPInfo(ctx, &t->before[i])) t->valid = 0;
        t->region[i] = _Unwind_GetRegionStart(ctx);
        t->cfa[i] = _Unwind_GetCFA(ctx);
        t->lsda[i] = _Unwind_GetLanguageSpecificData(ctx);
        return t->count == t->limit ? _URC_NORMAL_STOP : _URC_NO_REASON;
    }
    static __attribute__((noinline)) _Unwind_Reason_Code walk(struct trace *t, int depth) {
        if (depth == 0) {
            volatile _Unwind_Reason_Code rc = _Unwind_Backtrace(visit, t);
            return rc;
        }
        volatile _Unwind_Reason_Code rc = walk(t, depth - 1);
        return rc;
    }
    static int frames(int limit, int field) {
        struct trace t = {.limit = limit, .valid = 1};
        if (walk(&t, limit) != _URC_NORMAL_STOP || !t.valid || t.count != limit) return 0;
        uintptr_t start = (uintptr_t)walk;
        #ifdef __arm__
        start &= ~(uintptr_t)1;
        #endif
        for (int i = 0; i < limit; ++i) {
            switch (field) {
            case 0: break; /* Exact callback count and stop code above. */
            case 1:
                if (t.ip[i] <= start || (i == 1 && t.ip[i] == t.ip[0]) ||
                    (i > 1 && t.ip[i] != t.ip[1])) return 0;
                break;
            case 2: if (t.before[i] != 0) return 0; break;
            case 3: if (t.region[i] != start) return 0; break;
            case 4: if (!t.cfa[i] || (i && t.cfa[i] <= t.cfa[i-1])) return 0; break;
            case 5: if ((uintptr_t)_Unwind_FindEnclosingFunction((void *)(t.ip[i]-1)) != start) return 0; break;
            case 6: if (t.lsda[i] != NULL) return 0; break;
            default: return 0;
            }
        }
        return 1;
    }
    static _Unwind_Exception *expected;
    static int cleanups;
    static void cleanup(_Unwind_Reason_Code reason, _Unwind_Exception *e) {
        if (reason != _URC_FOREIGN_EXCEPTION_CAUGHT || e != expected ||
            e->exception_class != UINT64_C(0x5a5850524f424500)) abort();
        ++cleanups;
    }
    static int exception(int raise_first) {
        _Unwind_Exception e = {0};
        e.exception_class = UINT64_C(0x5a5850524f424500);
        e.exception_cleanup = cleanup;
        expected = &e;
        cleanups = 0;
        if (raise_first && (_Unwind_RaiseException(&e) != _URC_END_OF_STACK || cleanups)) return 0;
        _Unwind_DeleteException(&e);
        expected = NULL;
        return cleanups == 1;
    }
    '''


def checks():
    for field, (name, label) in enumerate((
        ('Backtrace', 'visitor stops at requested frame'),
        ('GetIP', 'distinct leaf and repeated recursive return addresses'),
        ('GetIPInfo', 'unadjusted ordinary call return address'),
        ('GetRegionStart', 'function entry matches live code'),
        ('GetCFA', 'caller frame addresses increase'),
        ('FindEnclosingFunction', 'interior instruction maps to function entry'),
        ('GetLanguageSpecificData', 'plain C frames have no exception table'),
    )):
        for limit in (1, 3, 9):
            yield '_Unwind_' + name, f'{label}, {limit} frames', f'ok = frames({limit}, {field});'
    yield '_Unwind_DeleteException', 'foreign cleanup receives the original object once', 'ok = exception(0);'
    yield '_Unwind_RaiseException', 'unhandled exception returns to its owner for cleanup', 'ok = exception(1);'
