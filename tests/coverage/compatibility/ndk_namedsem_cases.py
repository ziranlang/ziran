"""Bionic has no named semaphore service. Check its failure and side effects."""


def declarations():
    yield '#include <semaphore.h>'
    yield '#include <fcntl.h>'
    yield '#include <limits.h>'


def checks():
    for name in ('/zx-ndk-named', 'relative', '', '/path/name'):
        for args in ('0', 'O_CREAT,0600,0U', 'O_CREAT|O_EXCL,0644,7U'):
            yield 'sem_open', f'{name!r} with {args}', f'''
                char name[]="{name}";errno=71;
                sem_t *p=sem_open(name,{args});
                ok=p==SEM_FAILED && !p && errno==ENOSYS && !strcmp(name,"{name}");'''
        yield 'sem_unlink', f'unlink {name!r}', f'''
            char name[]="{name}";errno=71;
            ok=sem_unlink(name)==-1 && errno==ENOSYS && !strcmp(name,"{name}");'''
    for permits in (0, 1, 12, 'SEM_VALUE_MAX'):
        yield 'sem_close', f'preserve unnamed semaphore with {permits} permits', f'''
            sem_t sem;int before,after;
            if(sem_init(&sem,0,{permits}) || sem_getvalue(&sem,&before))return 90;
            errno=71;
            ok=sem_close(&sem)==-1 && errno==ENOSYS && !sem_getvalue(&sem,&after) &&
               before=={permits} && after==before;
            if(sem_destroy(&sem))return 91;'''
