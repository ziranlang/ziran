/* Linux loader control. The parent passes one read-only fd to each process. */
#define _GNU_SOURCE
#include <fcntl.h>
#include "zx/image.h"
#include "zx/runtime.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

int main(int argc, char **argv) {
  assert(argc == 4 || argc == 5);
  int fd = atoi(argv[1]);
  struct stat st;
  assert(!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size > 0);
  size_t size = st.st_size;
  const unsigned char *image = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
  assert(image != MAP_FAILED && !close(fd));
  /* The local file is authoritative. Check the same sealed fd we map,
     then validate the actual image even after an exact match. */
  if (argc == 5) {
    int peer = atoi(argv[4]);
    int required = F_SEAL_WRITE | F_SEAL_SEAL | F_SEAL_SHRINK | F_SEAL_GROW;
    int seals = fcntl(peer, F_GET_SEALS);
    struct stat info;
    const unsigned char *candidate = MAP_FAILED;
    if (seals >= 0 && (seals & required) == required && !fstat(peer, &info) &&
        S_ISREG(info.st_mode) && info.st_size == st.st_size &&
        size <= 64 * 1024 * 1024) {
      candidate = mmap(NULL, size, PROT_READ, MAP_PRIVATE, peer, 0);
    }
    close(peer);
    if (candidate != MAP_FAILED && !memcmp(candidate, image, size)) {
      munmap((void *)image, size);
      image = candidate;
      puts("adopted");
    } else {
      if (candidate != MAP_FAILED) {
        munmap((void *)candidate, size);
      }
      puts("private");
    }
  }
  for (int round = 0; round < atoi(argv[3]); round++) {
    ZxRuntime r = {0};
    char error[256];
    clock_t start = clock();
    int ok = !strcmp(argv[2], "eager")
                 ? zx_protected_load(&r, image, size, error, sizeof error)
                 : zx_protected_load_borrowed(&r, image, size, error, sizeof error);
    if (!ok) {
      fprintf(stderr, "%s\n", error);
      zx_dispose(&r);
      return 1;
    }
    unsigned decoded = 0;
    size_t instructions = 0;
    for (uint32_t i = 0; i < r.program.function_count; i++) {
      ZxFunction *f = &r.program.functions[i];
      decoded += !!f->decoded;
      instructions += f->length;
    }
    printf("%u %u %zu %.3f\n", r.program.function_count, decoded, instructions,
           1000.0 * (clock() - start) / CLOCKS_PER_SEC);
    fflush(stdout);
    assert(getchar() == '\n');
    for (uint32_t i = 0; i < r.program.function_count; i++) {
      if (r.program.functions[i].body) {
        zx_lazy_function(&r, i);
      }
    }
    zx_dispose(&r);
  }
  assert(!munmap((void *)image, size));
}
