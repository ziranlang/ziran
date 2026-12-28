"""Observe Bionic's main-thread destructor stack on return from main."""

SUITES = ()
LIBRARIES = {}


def groups():
    return {'__cxa_thread_atexit_impl': [
        'defer thread destructors across DSO finalization',
        'pass live arguments in reverse registration order across DSOs',
        'run newly registered thread destructors before older ones',
        'finish thread destructors before process finalizers on main return',
    ]}


def program():
    return r'''#include <stdlib.h>
#include <unistd.h>
#ifdef __ANDROID__
extern int __cxa_thread_atexit_impl(void (*)(void *), void *, void *);
extern int __cxa_atexit(void (*)(void *), void *, void *);
extern void __cxa_finalize(void *);
#endif
static char first, second, a='?', b='B', c='C', x='X', p='P';
static void emit(void *arg) {
  if (write(STDOUT_FILENO, arg, 1) != 1) _Exit(80);
}
static void nested(void *arg) {
  emit(arg);
  if (__cxa_thread_atexit_impl(emit, &c, &first)) _Exit(81);
}
int main(void) {
  if (__cxa_thread_atexit_impl(emit, &a, &first) || __cxa_atexit(emit, &x, &first) ||
      __cxa_thread_atexit_impl(nested, &b, &second) || __cxa_atexit(emit, &p, &second)) return 82;
  emit("(");
  __cxa_finalize(&first);
  emit(")");
  a = 'A';
  return 0;
}
'''


def parse(text):
    if text != '(X)BCAP':
        raise ValueError(f'Unexpected main-thread destructor order: {text!r}')
    return {name: [1] * len(cases) for name, cases in groups().items()}
