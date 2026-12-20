#define _GNU_SOURCE
#define CACHE_HIGH UINT64_C(32768)
#define CACHE_LOW UINT64_C(16384)
#define CACHE_COMPILER_NAME "retention-legacy"
#define CACHE_BOOTSTRAP_NAME "retention-bootstrap.py"
#define CACHE_TRANSLATOR_NAME "retention-translator"
#include "../src/compiler/driver/cache_retention.h"
#ifdef __linux__
#include <sys/prctl.h>
#endif

int main(int argc, char **argv) {
  if (argc > 1 && !strncmp(argv[1], "legacy", 6)) {
#ifdef __linux__
    if (!strcmp(argv[1], "legacy-private")) {
      prctl(PR_SET_DUMPABLE, 0);
    }
#endif
    puts("ready");
    fflush(stdout);
    getchar();
    return 0;
  }
  cache_begin();
  if (argc > 1 && !strcmp(argv[1], "hold")) {
    puts("ready");
    fflush(stdout);
    getchar();
  }
  if (argc > 1 && !strcmp(argv[1], "descendant")) {
    pid_t pid = fork();
    if (pid < 0) {
      return 1;
    }
    if (!pid) {
      puts("ready");
      fflush(stdout);
      getchar();
      _exit(0);
    }
  }
  return 0;
}
