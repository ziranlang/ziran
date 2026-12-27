"""Exercise Bionic signal masks, synchronous delivery and pending standard signals."""


def declarations():
    yield '#include <signal.h>'
    yield '''#ifdef __ANDROID__
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
extern int sigblock(int);
extern int sigsetmask(int);
#endif
static volatile sig_atomic_t hits, seen;
static void note(int number) {
    ++hits;
    seen = number;
}
static int blocked(int number) {
    sigset64_t current;
    if (sigprocmask64(SIG_BLOCK,NULL,&current)) return -1;
    return sigismember64(&current,number);
}
static volatile sig_atomic_t depth, peak;
static void recurse(int number) {
    ++depth;
    if (peak < depth) peak = depth;
    ++hits;
    if (hits == 1) raise(number);
    --depth;
}
static volatile sig_atomic_t self_masked, peer_masked;
static void inspect_mask(int number) {
    ++hits;
    self_masked = blocked(number);
    peer_masked = blocked(SIGUSR2);
}'''


def checks():
    for suffix in ('', '64'):
        for base in ('sigprocmask', 'pthread_sigmask'):
            call = base + suffix
            init = f'''sigset{suffix}_t old, current, change;
                if (sigemptyset{suffix}(&change) || {call}(SIG_SETMASK,&change,&old)) return 2;'''
            restore = f'if ({call}(SIG_SETMASK,&old,NULL)) return 3;'
            for num in ('SIGHUP', 'SIGUSR1', 'SIGUSR2', 'SIGKILL', 'SIGSTOP', 'SIGWINCH', 'SIGSYS'):
                expected = int(num not in ('SIGKILL', 'SIGSTOP'))
                yield call, f'block and unblock {num}', init + f'''
                    ok = !sigaddset{suffix}(&change,{num}) && !{call}(SIG_BLOCK,&change,&current) &&
                         !sigismember{suffix}(&current,{num}) && blocked({num}) == {expected} &&
                         !{call}(SIG_UNBLOCK,&change,&current) && sigismember{suffix}(&current,{num}) == {expected} &&
                         !blocked({num});''' + restore
            for how in ('-1', '3', '99'):
                expected = '== EINVAL && errno == 73' if base.startswith('pthread') else '== -1 && errno == EINVAL'
                yield call, f'invalid operation {how}', init + f'''
                    errno = 73;
                    ok = {call}({how},&change,NULL) {expected} && !{call}({how},NULL,&current) &&
                         !sigismember{suffix}(&current,SIGUSR1);''' + restore
            if suffix:
                yield call, 'reserved and real-time bits', init + f'''
                    if (sigfillset64(&change) || {call}(SIG_SETMASK,&change,NULL)) return 4;
                    ok = 1;
                    if ({call}(SIG_BLOCK,NULL,&current)) return 5;
                    for (int i=1;i<=64;++i) {{
                        int allowed = i!=SIGKILL && i!=SIGSTOP && (i<33 || i>=SIGRTMIN);
                        if (sigismember64(&current,i)!=allowed) ok=0;
                    }}''' + restore
        for number in ('SIGUSR1', 'SIGUSR2'):
            for count in (1, 3):
                yield 'sigpending' + suffix, f'{count} raises of {number} while blocked', f'''
                    sigset{suffix}_t saved, change, pending;
                    if (sigemptyset{suffix}(&change) || sigaddset{suffix}(&change,{number}) ||
                        sigprocmask{suffix}(SIG_BLOCK,&change,&saved)) return 6;
                    void (*old)(int) = signal({number},note);
                    if (old == SIG_ERR) return 7;
                    hits = 0; seen = 0;
                    for (int i=0;i<{count};i++) if (raise({number})) return 8;
                    ok = hits == 0 && !sigpending{suffix}(&pending) && sigismember{suffix}(&pending,{number})==1;
                    if (sigprocmask{suffix}(SIG_UNBLOCK,&change,NULL)) return 9;
                    ok = ok && hits==1 && seen=={number} && !sigpending{suffix}(&pending) &&
                         !sigismember{suffix}(&pending,{number}) && !raise({number}) && hits==2;
                    if (signal({number},old)==SIG_ERR || sigprocmask{suffix}(SIG_SETMASK,&saved,NULL)) return 10;'''
    for number in ('SIGUSR1', 'SIGUSR2'):
        start = f'''sigset64_t saved;
            if (sigprocmask64(SIG_BLOCK,NULL,&saved)) return 11;
            void (*old)(int) = signal({number},note);
            if (old == SIG_ERR) return 12;
            hits = 0; seen = 0;'''
        finish = f'''if (signal({number},old)==SIG_ERR || sigprocmask64(SIG_SETMASK,&saved,NULL)) return 13;'''
        yield 'sighold', f'hold {number} twice', start + f'''
            ok = !sighold({number}) && !sighold({number}) && blocked({number})==1 && !raise({number}) && !hits;
            if (sigrelse({number})) return 14;
            ok = ok && hits==1 && seen=={number};''' + finish
        yield 'sigrelse', f'release pending {number} twice', start + f'''
            if (sighold({number}) || raise({number})) return 15;
            ok = !hits && !sigrelse({number}) && hits==1 && !blocked({number}) && !sigrelse({number}) && hits==1;
            ''' + finish
        yield 'sigignore', f'ignore pending {number}', start + f'''
            sigset64_t pending;
            if (sighold({number}) || raise({number})) return 16;
            ok = !sigignore({number}) && !sigpending64(&pending) && !sigismember64(&pending,{number}) &&
                 !sigrelse({number}) && !raise({number}) && !hits && signal({number},note)==SIG_IGN;
            ''' + finish
        yield 'sigset', f'hold, repeat, restore {number}', start + f'''
            ok = sigset({number},SIG_HOLD)==note && blocked({number})==1 &&
                 sigset({number},SIG_HOLD)==SIG_HOLD && !raise({number}) && !hits &&
                 sigset({number},note)==SIG_HOLD && !blocked({number}) && hits==1 &&
                 sigset({number},SIG_IGN)==note && !raise({number}) && hits==1;
            ''' + finish
        for call in ('sigblock', 'sigsetmask'):
            yield call, f'previous mask for {number}', f'''
                int first = 1 << (SIGINT-1), second = 1 << ({number}-1);
                int saved = sigsetmask(first);
                int previous = {call}(second);
                ok = (previous & (first|second)) == first && blocked(SIGINT)=={int(call=='sigblock')} &&
                     blocked({number})==1 && (sigsetmask(saved) & second)==second;'''
    for signal in ('-1', '0', '65'):
        for name in ('sighold', 'sigrelse', 'sigignore', 'sigset'):
            call = f'sigset({signal},SIG_HOLD)==SIG_ERR' if name=='sigset' else f'{name}({signal}) == -1'
            yield name, f'invalid number {signal}', f'errno = 0; ok = {call} && errno==EINVAL;'
    for suffix in ('', '64'):
        op = 'sigaction' + suffix
        for flags in ('0', 'SA_RESTART', 'SA_NODEFER', 'SA_RESETHAND', 'SA_RESTART | SA_NODEFER'):
            yield op, flags + ' with second signal masked', f'''
                struct {op} next, old, queried;
                memset(&next,0,sizeof next);
                next.sa_handler = inspect_mask;
                next.sa_flags = {flags};
                sigset{suffix}_t saved, clear;
                if (sigemptyset{suffix}(&clear) || sigprocmask{suffix}(SIG_SETMASK,&clear,&saved)) return 32;
                if (sigaddset{suffix}(&next.sa_mask,SIGUSR2) || {op}(SIGUSR1,&next,&old)) return 33;
                hits=0; peer_masked=0; self_masked=0;
                ok = !raise(SIGUSR1) && hits==1 && self_masked=={int('SA_NODEFER' not in flags)} && peer_masked==1 &&
                     !blocked(SIGUSR1) && !blocked(SIGUSR2) && !{op}(SIGUSR1,NULL,&queried) &&
                     queried.sa_handler == {'SIG_DFL' if 'SA_RESETHAND' in flags else 'inspect_mask'} &&
                     sigismember{suffix}(&queried.sa_mask,SIGUSR2)==1;
                if ({op}(SIGUSR1,&old,NULL) || sigprocmask{suffix}(SIG_SETMASK,&saved,NULL)) return 34;'''
        for number in ('-1', '0', 'SIGKILL','SIGSTOP', '65'):
            yield op, 'reject handler for ' + number, f'''
                struct {op} next;
                memset(&next,0,sizeof next); next.sa_handler=note; errno=0;
                ok = {op}({number},&next,NULL)==-1 && errno==EINVAL;'''
    for interrupt in (0, 1, -7):
        yield 'siginterrupt', f'change restart flag, interrupt {interrupt}', f'''
            struct sigaction old, fresh, current;
            memset(&fresh,0,sizeof fresh); fresh.sa_handler=note;
            if (sigaction(SIGUSR1,&fresh,&old)) return 35;
            ok = !siginterrupt(SIGUSR1,{interrupt}) && !sigaction(SIGUSR1,NULL,&current) &&
                 current.sa_handler==note && !!(current.sa_flags & SA_RESTART)=={int(not interrupt)};
            if (sigaction(SIGUSR1,&old,NULL)) return 36;'''
    for number in ('SIGUSR1', 'SIGRTMIN', 'SIGRTMAX'):
        for ignore in (False, True):
            yield 'sigpending64', f'three blocked {number}, ignored {ignore}', f'''
                sigset64_t saved, change, pending;
                if (sigemptyset64(&change) || sigaddset64(&change,{number}) ||
                    sigprocmask64(SIG_BLOCK,&change,&saved)) return 37;
                void (*old)(int) = signal({number},{'SIG_IGN' if ignore else 'note'});
                if (old==SIG_ERR) return 38;
                hits = 0; seen = 0;
                for (int i=0;i<3;++i) if (raise({number})) return 39;
                ok = !hits && !sigpending64(&pending) && sigismember64(&pending,{number})==1;
                if (signal({number},note)==SIG_ERR || sigprocmask64(SIG_UNBLOCK,&change,NULL)) return 40;
                ok = ok && hits=={1 if number=='SIGUSR1' else 3} && seen=={number} &&
                     !sigpending64(&pending) && !sigismember64(&pending,{number});
                if (signal({number},old)==SIG_ERR || sigprocmask64(SIG_SETMASK,&saved,NULL)) return 41;'''
    for suffix in ('', '64'):
        op = 'sigaction' + suffix
        for nodefer in (False, True):
            yield op, f'recursive delivery, nodefer {nodefer}', f'''
                struct {op} next, old;
                memset(&next,0,sizeof next);
                next.sa_handler = recurse;
                next.sa_flags = {'SA_NODEFER' if nodefer else '0'};
                sigset{suffix}_t saved, clear;
                if (sigemptyset{suffix}(&clear) || sigprocmask{suffix}(SIG_SETMASK,&clear,&saved)) return 42;
                if ({op}(SIGUSR1,&next,&old)) return 43;
                hits = depth = peak = 0;
                ok = !raise(SIGUSR1) && hits==2 && !depth && peak=={2 if nodefer else 1};
                if ({op}(SIGUSR1,&old,NULL) || sigprocmask{suffix}(SIG_SETMASK,&saved,NULL)) return 44;'''
        for how in ('SIG_SETMASK','SIG_UNBLOCK'):
            yield 'sigprocmask'+suffix, 'reserved bit after '+how, f'''
                sigset{suffix}_t saved, change;
                if (sigemptyset{suffix}(&change) || sigaddset{suffix}(&change,32)) return 45;
                if (sigprocmask{suffix}({how},&change,&saved)) return 46;
                ok = blocked(32)==1;
                if (sigprocmask{suffix}(SIG_SETMASK,&saved,NULL)) return 47;'''
