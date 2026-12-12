#ifndef ZIRAN_SIGNAL_H
#define ZIRAN_SIGNAL_H
/* Synchronous C signal delivery within a ZX image. Host process signals
 * remain the responsibility of the embedding application. */
typedef int sig_atomic_t;
typedef void (*__c_handler)(int);
#define SIGABRT 1
#define SIGFPE 2
#define SIGILL 3
#define SIGINT 4
#define SIGSEGV 5
#define SIGTERM 6

static inline void __c_ignore(int number) {
  (void)number;
}

static inline void __c_signal_error(int number) {
  (void)number;
}

#define SIG_IGN __c_ignore
#define SIG_ERR __c_signal_error
#define SIG_DFL ((__c_handler)0)
static __c_handler __c_handlers[7];

static inline __c_handler signal(int number, __c_handler action) {
  if (number < 1 || number > 6 || action == SIG_ERR) {
    return SIG_ERR;
  }
  __c_handler old = __c_handlers[number];
  __c_handlers[number] = action;
  return old;
}

static inline int raise(int number) {
  if (number < 1 || number > 6) {
    return -1;
  }
  __c_handler action = __c_handlers[number];
  if (action == SIG_IGN) {
    return 0;
  }
  if (!action) {
    return -1;
  }
  __c_handlers[number] = SIG_DFL;
  action(number);
  return 0;
}
#endif
