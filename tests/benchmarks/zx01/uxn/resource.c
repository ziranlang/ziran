/* Linux child-only resources; the Python driver is excluded from peak RSS. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static long long now(void) {
  struct timespec t;
  if (clock_gettime(CLOCK_MONOTONIC, &t)) {
    exit(2);
  }
  return (long long)t.tv_sec * 1000000000 + t.tv_nsec;
}

int main(int argc, char **argv) {
  if (argc < 2) {
    return 2;
  }
  long long start = now();
  pid_t child = fork();
  if (child < 0) {
    return 2;
  }
  if (child == 0) {
    execv(argv[1], argv + 1);
    perror("execv");
    _exit(127);
  }
  int status;
  struct rusage usage;
  if (wait4(child, &status, 0, &usage) != child) {
    return 2;
  }
  long long elapsed = now() - start;
  if (!WIFEXITED(status) || WEXITSTATUS(status)) {
    return 1;
  }
  long long cpu =
      ((long long)usage.ru_utime.tv_sec + usage.ru_stime.tv_sec) * 1000000000 +
      ((long long)usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) * 1000;
  fprintf(stderr, "ZX01_RESOURCE %lld %ld %lld\n", elapsed, usage.ru_maxrss, cpu);
  return 0;
}
