"""x86 Bionic exception-mask transitions and synchronous explicit raises."""


def declarations():
    yield '#include <fenv.h>'
    yield '#include <signal.h>'
    yield '#include <setjmp.h>'
    yield '''static jmp_buf resume;
        static volatile sig_atomic_t caught;
        static void on_fpe(int number) {
            caught = number;
            longjmp(resume, 1);
        }
        static int delivers(int mask, int update) {
            fenv_t saved, enabled;
            if (feholdexcept(&saved)) return 0;
            void (*previous)(int) = signal(SIGFPE, on_fpe);
            if (previous == SIG_ERR) return 0;
            caught = 0;
            if (!setjmp(resume)) {
                if (feenableexcept(mask) || fegetexcept() != mask) return 0;
                if (update) {
                    if (feholdexcept(&enabled) || feraiseexcept(mask)) return 0;
                    feupdateenv(&enabled);
                } else {
                    feraiseexcept(mask);
                }
            }
            return !fesetenv(&saved) && signal(SIGFPE, previous) != SIG_ERR && caught == SIGFPE;
        }'''


def checks():
    flags = ('FE_INVALID', 'FE_DIVBYZERO', 'FE_OVERFLOW', 'FE_UNDERFLOW', 'FE_INEXACT')
    for flag in flags:
        for update, trigger in enumerate(('feraiseexcept', 'feupdateenv')):
            yield 'feenableexcept', f'{flag}, {trigger} delivers SIGFPE', f'ok = delivers({flag}, {update});'
        yield 'fedisableexcept', f'{flag}, flags stay observable without a trap', f'''
            fenv_t saved; if (feholdexcept(&saved)) return 10;
            ok = !feenableexcept({flag}) && fedisableexcept({flag}) == {flag} &&
                 !fegetexcept() && !feraiseexcept({flag}) && fetestexcept({flag}) == {flag};
            if (fesetenv(&saved)) return 11;'''
    for mask in ('0', *flags, 'FE_DIVBYZERO | FE_OVERFLOW', 'FE_ALL_EXCEPT', '0x40000000'):
        label = f'mask {mask}'
        setup = f'''fenv_t saved; if (feholdexcept(&saved)) return 12;
                     int requested = {mask}, bits = requested & FE_ALL_EXCEPT;'''
        restore = 'if (fesetenv(&saved)) return 13;'
        yield 'feenableexcept', label + ', union and repeat', setup + '''
            ok = feenableexcept(FE_INVALID) == 0 && feenableexcept(requested) == FE_INVALID &&
                 feenableexcept(requested) == (FE_INVALID | bits) &&
                 fegetexcept() == (FE_INVALID | bits);''' + restore
        yield 'fedisableexcept', label + ', clear subset and repeat', setup + '''
            int left = FE_ALL_EXCEPT & ~bits;
            ok = !feenableexcept(FE_ALL_EXCEPT) && fedisableexcept(requested) == FE_ALL_EXCEPT &&
                 fedisableexcept(requested) == left && fegetexcept() == left;''' + restore
        yield 'fegetexcept', label + ', hold, restore, reset', setup + '''
            fenv_t enabled;
            ok = !fegetexcept() && !feenableexcept(requested) && fegetexcept() == bits &&
                 !feholdexcept(&enabled) && !fegetexcept() && !fesetenv(&enabled) &&
                 fegetexcept() == bits && !fesetenv(FE_DFL_ENV) && !fegetexcept();''' + restore
