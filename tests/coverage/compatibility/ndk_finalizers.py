"""Process-wide finalizers with explicit DSO selection and immediate termination."""

SUITES = ()
LIBRARIES = {}


def groups():
    return {
        '__cxa_atexit': ['pass callback arguments and register during finalization',
                         'interleave ordinary and argument-bearing exit callbacks'],
        '__cxa_finalize': ['select by DSO in reverse order', 'remove before reentrant finalization',
                           'repeat selection without replay', 'drain remaining callbacks on exit'],
        '_Exit': ['skip pending output and older handlers with the requested zero status'],
    }


def program():
    return r'''#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
extern int __cxa_atexit(void (*)(void *), void *, void *);
extern void __cxa_finalize(void *);
static char first, second, a='A', b='B', c='C', d='D', e='E', f='F';
static char buffer[128];
static void mark(char byte) {
  if (write(STDOUT_FILENO,&byte,1)!=1) _Exit(80);
}
static void emit(void *p) { mark(*(char *)p); }
static void stop(void) { mark('.'); _Exit(0); }
static void skipped(void) { mark('!'); }
static void plain(void) { mark('P'); }
static void recurse(void *p) {
  emit(p);
  if (__cxa_atexit(emit,&d,&first)) _Exit(85);
  __cxa_finalize(&first);
  mark(')');
}
int main(void) {
  if (setvbuf(stdout,buffer,_IOFBF,sizeof buffer) || fputs("pending",stdout)<0) return 81;
  if (atexit(skipped) || atexit(stop) || __cxa_atexit(emit,&a,&first) ||
      __cxa_atexit(emit,&b,&second) || __cxa_atexit(recurse,&c,&first)) return 82;
  mark('(');
  __cxa_finalize(&first);
  mark('/');
  __cxa_finalize(&first);
  mark('/');
  if (__cxa_atexit(emit,&e,&first) || atexit(plain) || __cxa_atexit(emit,&f,&second)) return 83;
  exit(84);
  return 86;
}
'''


def parse(text):
    if text != '(CDA)//FPEB.':
        raise ValueError(f'Unexpected finalizer order or output: {text!r}')
    return {name: [1] * len(cases) for name, cases in groups().items()}
