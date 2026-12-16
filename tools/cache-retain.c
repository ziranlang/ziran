#define _GNU_SOURCE
#include "../src/compiler/cache_retention.h"

int main(int argc, char **argv) {
  cache_force = argc < 2;
  cache_begin();
  if (argc < 2) {
    cache_force = 0;
    cache_finish();
    if (cache_before || cache_after) {
      printf("ziran cache: %s; before=%llu after=%llu bytes\n", cache_status,
             (unsigned long long)cache_before, (unsigned long long)cache_after);
    } else {
      printf("ziran cache: %s\n", cache_status);
    }
    return 0;
  }
  char fd[32];
  snprintf(fd, sizeof fd, "%d", cache_lease);
  setenv("ZIRAN_CACHE_LEASE_FD", fd, 1);
  pid_t child = fork();
  if (child < 0) {
    return 1;
  }
  if (!child) {
    execvp(argv[1], argv + 1);
    perror(argv[1]);
    _exit(127);
  }
  int status;
  while (waitpid(child, &status, 0) < 0) {
    if (errno != EINTR) {
      return 1;
    }
  }
  return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}
