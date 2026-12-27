"""Verify actual returns and saved masks on nonlocal jumps."""


def declarations():
    yield '#include <setjmp.h>'
    yield '''static sigjmp_buf signal_jump;
static volatile sig_atomic_t handler_blocked;
static void jump_back(int number) {
    handler_blocked = blocked(number);
    siglongjmp(signal_jump, 23);
}'''


def checks():
    for save in (0, 1):
        for result in (0, -17, 29):
            name = 'sigsetjmp' if result==0 else 'siglongjmp'
            yield name, f'save {save}, jump {result}', f'''
                sigjmp_buf here; sigset_t saved,one;
                volatile int stage=0;
                if (sigemptyset(&one) || sigaddset(&one,SIGUSR1) || sigprocmask(SIG_UNBLOCK,&one,&saved)) return 17;
                switch(sigsetjmp(here,{save})) {{
                  case 0:
                    stage=9;
                    if (sigprocmask(SIG_BLOCK,&one,NULL)) return 18;
                    siglongjmp(here,{result});
                    return 19;
                  case {result or 1}: ok = stage==9 && blocked(SIGUSR1)=={int(not save)}; break;
                  default: return 20;
                }}
                if (sigprocmask(SIG_SETMASK,&saved,NULL)) return 21;'''
    for name, jump in (('_setjmp', 0), ('_longjmp', 75), ('_longjmp', -11)):
        yield name, f'no mask restore, jump {jump}', f'''
            jmp_buf here; sigset_t saved,one;
            if (sigemptyset(&one) || sigaddset(&one,SIGUSR1) || sigprocmask(SIG_BLOCK,&one,&saved)) return 22;
            switch (_setjmp(here)) {{
              case 0:
                if (sigprocmask(SIG_UNBLOCK,&one,NULL)) return 23;
                _longjmp(here,{jump});
                return 24;
              case {jump or 1}: ok = !blocked(SIGUSR1); break;
              default: return 25;
            }}
            if (sigprocmask(SIG_SETMASK,&saved,NULL)) return 26;'''
    for save in (0,1):
        yield 'siglongjmp', f'leave handler, save {save}', f'''
            sigset_t saved,one;
            if (sigemptyset(&one) || sigaddset(&one,SIGUSR1) || sigprocmask(SIG_UNBLOCK,&one,&saved)) return 27;
            void (*old)(int) = signal(SIGUSR1,jump_back);
            if (old==SIG_ERR) return 28;
            handler_blocked = 0;
            switch (sigsetjmp(signal_jump,{save})) {{
              case 0: raise(SIGUSR1); return 29;
              case 23: ok = handler_blocked==1 && blocked(SIGUSR1)=={1-save}; break;
              default: return 30;
            }}
            if (signal(SIGUSR1,old)==SIG_ERR || sigprocmask(SIG_SETMASK,&saved,NULL)) return 31;'''
