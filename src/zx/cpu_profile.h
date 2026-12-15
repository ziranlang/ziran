#ifndef ZIRAN_ZX_CPU_PROFILE_H
#define ZIRAN_ZX_CPU_PROFILE_H

/* Optional Linux runner diagnostics. Sample the launch thread's CPU clock,
   not application wall time. Resolve symbols only after sampling stops and
   before the program and its providers are unloaded. */
#if defined(__linux__) && defined(__GLIBC__) &&                                        \
    (defined(__x86_64__) || defined(__aarch64__))
#include <dlfcn.h>
#include <errno.h>
#include <signal.h>
#include <stdatomic.h>
#include <sys/syscall.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

#define ZX_CPU_SAMPLE_LIMIT 65536
static _Atomic(uintptr_t) cpu_pcs[ZX_CPU_SAMPLE_LIMIT];
static volatile sig_atomic_t cpu_count, cpu_overruns;
static timer_t cpu_timer;
static struct sigaction cpu_previous;

static void cpu_sample(int signal_number, siginfo_t *info, void *context) {
  (void)signal_number;
  if (info->si_code != SI_TIMER || info->si_value.sival_ptr != &cpu_timer ||
      cpu_count >= ZX_CPU_SAMPLE_LIMIT) {
    return;
  }
  const ucontext_t *state = context;
#ifdef __x86_64__
  uintptr_t pc = state->uc_mcontext.gregs[REG_RIP];
#else
  uintptr_t pc = state->uc_mcontext.pc;
#endif
  atomic_store_explicit(&cpu_pcs[cpu_count], pc, memory_order_relaxed);
  if (info->si_overrun > 0 && info->si_overrun <= SIG_ATOMIC_MAX - cpu_overruns) {
    cpu_overruns += info->si_overrun;
  }
  ++cpu_count;
}

static void cpu_profile_start(void) {
  sigset_t mask;
  if (sigprocmask(SIG_SETMASK, NULL, &mask) || sigismember(&mask, SIGPROF) ||
      sigaction(SIGPROF, NULL, &cpu_previous) || cpu_previous.sa_handler != SIG_DFL) {
    zx_error("CPU profiling requires an unused, unblocked SIGPROF");
  }
  if (!atomic_is_lock_free(&cpu_pcs[0])) {
    zx_error("CPU sampling requires lock-free pointer stores");
  }
  struct sigaction action = {.sa_sigaction = cpu_sample,
                             .sa_flags = SA_SIGINFO | SA_RESTART};
  sigemptyset(&action.sa_mask);
  struct sigevent notify = {.sigev_notify = SIGEV_THREAD_ID,
                            .sigev_signo = SIGPROF,
                            .sigev_value.sival_ptr = &cpu_timer};
  notify._sigev_un._tid = (pid_t)syscall(SYS_gettid);
  struct itimerspec interval = {{0, 1000000}, {0, 1000000}};
  if (sigaction(SIGPROF, &action, NULL) ||
      timer_create(CLOCK_THREAD_CPUTIME_ID, &notify, &cpu_timer) ||
      timer_settime(cpu_timer, 0, &interval, NULL)) {
    zx_error("cannot start CPU sampling: %s", strerror(errno));
  }
}

static void cpu_profile_finish(const char *path) {
  sigset_t block, previous;
  sigemptyset(&block);
  sigaddset(&block, SIGPROF);
  if (sigprocmask(SIG_BLOCK, &block, &previous) || timer_delete(cpu_timer)) {
    zx_error("cannot stop CPU sampling");
  }
  struct timespec immediate = {0};
  while (sigtimedwait(&block, NULL, &immediate) >= 0 || errno == EINTR) {
  }
  if (errno != EAGAIN || sigaction(SIGPROF, &cpu_previous, NULL) ||
      sigprocmask(SIG_SETMASK, &previous, NULL)) {
    zx_error("cannot restore CPU profiling signal");
  }
  FILE *out = fopen(path, "w");
  if (!out) {
    zx_error("cannot create CPU profile: %s", path);
  }
  fprintf(out,
          "# launch-thread-cpu interval_us=1000 samples=%d "
          "limit=%d overruns=%d\nobject\toffset\tsymbol\n",
          (int)cpu_count, ZX_CPU_SAMPLE_LIMIT, (int)cpu_overruns);
  for (int i = 0; i < cpu_count; ++i) {
    uintptr_t pc = atomic_load_explicit(&cpu_pcs[i], memory_order_relaxed);
    Dl_info location = {0};
    if (!dladdr((void *)pc, &location) || !location.dli_fname) {
      fputs("?\t0\t?\n", out);
      continue;
    }
    const char *base = strrchr(location.dli_fname, '/');
    fprintf(out, "%s\t%" PRIxPTR "\t%s\n", base ? base + 1 : location.dli_fname,
            pc - (uintptr_t)location.dli_fbase,
            location.dli_sname ? location.dli_sname : "?");
  }
  if (ferror(out) || fclose(out)) {
    zx_error("cannot finish CPU profile: %s", path);
  }
}
#else
static void cpu_profile_start(void) {
  zx_error("CPU profiling requires Linux glibc x86-64 or AArch64");
}

static void cpu_profile_finish(const char *path) {
  (void)path;
}
#endif
#endif
