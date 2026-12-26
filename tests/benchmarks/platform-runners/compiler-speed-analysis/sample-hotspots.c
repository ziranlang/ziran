/* Linux/x86-64 diagnostic CPU-PC sampling; never linked into the compiler. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <link.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <ucontext.h>
#include <unistd.h>

static int output = -1;
static char images_path[4096];
static uint64_t image[3] = {UINT64_C(0x5a4952414e504331), 0, 0};
static volatile sig_atomic_t dropped;

static int locate(struct dl_phdr_info *info, size_t size, void *context) {
  (void)size;
  (void)context;
  if (info->dlpi_name && *info->dlpi_name) {
    return 0;
  }
  image[1] = info->dlpi_addr;
  for (unsigned i = 0; i < info->dlpi_phnum; ++i) {
    const ElfW(Phdr) *p = &info->dlpi_phdr[i];
    if (p->p_type == PT_LOAD && p->p_vaddr + p->p_memsz > image[2]) {
      image[2] = p->p_vaddr + p->p_memsz;
    }
  }
  return 1;
}

/* Object inventories run outside the signal handler. */
static int object_ranges(struct dl_phdr_info *info, size_t size, void *context) {
  (void)size;
  FILE *file = context;
  const char *name =
      info->dlpi_name && *info->dlpi_name ? info->dlpi_name : "$COMPILER";
  for (unsigned i = 0; i < info->dlpi_phnum; i++) {
    const ElfW(Phdr) *p = &info->dlpi_phdr[i];
    if (p->p_type == PT_LOAD && (p->p_flags & PF_X)) {
      fprintf(file, "%llx %llx %llx\t%s\n", (unsigned long long)info->dlpi_addr,
              (unsigned long long)(info->dlpi_addr + p->p_vaddr),
              (unsigned long long)(info->dlpi_addr + p->p_vaddr + p->p_memsz), name);
    }
  }
  return 0;
}

static void save_objects(const char *mode) {
  FILE *file = fopen(images_path, mode);
  if (!file) {
    _exit(124);
  }
  dl_iterate_phdr(object_ranges, file);
  if (ferror(file) || fclose(file)) {
    _exit(125);
  }
}

static void sample(int signal, siginfo_t *info, void *context) {
  (void)signal;
  (void)info;
  int saved = errno;
  const ucontext_t *state = context;
  uint64_t pc = state->uc_mcontext.gregs[REG_RIP];
  if (write(output, &pc, sizeof pc) != sizeof pc) {
    dropped = 1;
  }
  errno = saved;
}

__attribute__((constructor)) static void start(void) {
  const char *prefix = getenv("ZIRAN_SAMPLE_PREFIX");
  if (!prefix || !*prefix) {
    return;
  }
  char arguments[4096];
  int command = open("/proc/self/cmdline", O_RDONLY | O_CLOEXEC);
  ssize_t length = command < 0 ? -1 : read(command, arguments, sizeof arguments - 1);
  if (command >= 0) {
    close(command);
  }
  if (length <= 0) {
    _exit(118);
  }
  arguments[length] = 0;
  const char *name = strrchr(arguments, '/');
  name = name ? name + 1 : arguments;
  size_t first = strlen(arguments) + 1;
  if (strcmp(name, "ziran-compile") || first >= (size_t)length ||
      strcmp(arguments + first, "build")) {
    return;
  }
  char path[4096];
  if (snprintf(path, sizeof path, "%s-%ld.bin", prefix, (long)getpid()) >=
      (int)sizeof path) {
    _exit(119);
  }
  output = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
  if (output < 0) {
    _exit(120);
  }
  if (snprintf(images_path, sizeof images_path, "%s-%ld.images", prefix,
               (long)getpid()) >= (int)sizeof images_path) {
    _exit(119);
  }
  save_objects("wx");
  dl_iterate_phdr(locate, NULL);
  if (!image[2] || write(output, image, sizeof image) != sizeof image) {
    _exit(121);
  }
  struct sigaction action = {.sa_sigaction = sample, .sa_flags = SA_SIGINFO};
  sigemptyset(&action.sa_mask);
  struct itimerval timer = {.it_interval = {.tv_usec = 1000},
                            .it_value = {.tv_usec = 1000}};
  if (sigaction(SIGPROF, &action, NULL) || setitimer(ITIMER_PROF, &timer, NULL)) {
    _exit(122);
  }
}

__attribute__((destructor)) static void finish(void) {
  if (output < 0) {
    return;
  }
  struct itimerval timer = {0};
  setitimer(ITIMER_PROF, &timer, NULL);
  close(output);
  save_objects("a");
  if (dropped) {
    _exit(123);
  }
}
