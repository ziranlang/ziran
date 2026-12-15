#ifndef ZIRAN_COMPILER_CHECKOUT_H
#define ZIRAN_COMPILER_CHECKOUT_H

#if defined(__linux__) && defined(ZIRAN_COMPILER_INPUTS) && defined(ZIRAN_RUNNER_INPUTS)
#include <fcntl.h>
#include <glob.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* This query runs in its own process. It can change to the checkout without
   changing how the compiler later resolves arguments from the caller. */
static int checkout_input(const char *path, struct timespec built) {
  struct stat info;
  if (stat(path, &info) || !S_ISREG(info.st_mode)) {
    return 0;
  }
  return info.st_mtim.tv_sec < built.tv_sec ||
         (info.st_mtim.tv_sec == built.tv_sec && info.st_mtim.tv_nsec <= built.tv_nsec);
}

static int checkout_target(int dir, const char *name, char *inputs) {
  struct stat info;
  if (fstatat(dir, name, &info, 0) || !S_ISREG(info.st_mode)) {
    return 0;
  }
  char *state;
  for (char *file = strtok_r(inputs, " ", &state); file;
       file = strtok_r(NULL, " ", &state)) {
    if (!strchr(file, '*')) {
      if (!checkout_input(file, info.st_mtim)) {
        return 0;
      }
      continue;
    }
    glob_t matches = {0};
    int current = glob(file, GLOB_ERR | GLOB_NOSORT, NULL, &matches) == 0;
    for (size_t i = 0; current && i < matches.gl_pathc; i++) {
      current = checkout_input(matches.gl_pathv[i], info.st_mtim);
    }
    globfree(&matches);
    if (!current) {
      return 0;
    }
  }
  return 1;
}

static int checkout_current(void) {
  const char *root = getenv("ZIRAN_ROOT"), *build = getenv("BUILD_DIR");
  if (!root || !build || chdir(root)) {
    return 0;
  }
  int dir = open(build, O_DIRECTORY | O_RDONLY | O_CLOEXEC);
  if (dir < 0) {
    return 0;
  }
  char compiler[] = ZIRAN_COMPILER_INPUTS;
  char runner[] = ZIRAN_RUNNER_INPUTS;
  int current = checkout_target(dir, "ziran-compile", compiler) &&
                checkout_target(dir, "ziran-run", runner);
  close(dir);
  return current;
}
#else
static int checkout_current(void) {
  return 0;
}
#endif
#endif
