#define _GNU_SOURCE
#include "driver.h"
#include "packages.h"
#include <ftw.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../platform/compat.h"

void driver_argument(Driver *d, const char *arg) {
  if (d->count + 1 >= d->capacity) {
    d->capacity = d->capacity ? d->capacity * 2 : 64;
    d->args = realloc(d->args, d->capacity * sizeof *d->args);
    if (!d->args) {
      zx_error("out of memory");
    }
  }
  d->args[d->count++] = (char *)arg;
  d->args[d->count] = NULL;
}

static pid_t start(Driver *d, int output) {
  pid_t child = fork();
  if (child < 0) {
    zx_error("cannot start %s", d->args[0]);
  }
  if (!child) {
    if (output >= 0 && dup2(output, STDOUT_FILENO) < 0) {
      _exit(126);
    }
    if (output >= 0) {
      close(output);
    }
    execvp(d->args[0], d->args);
    perror(d->args[0]);
    _exit(127);
  }
  return child;
}

static int wait_for(Driver *d, pid_t child) {
  int status;
  while (waitpid(child, &status, 0) < 0) {
    if (errno != EINTR) {
      zx_error("cannot wait for %s", d->args[0]);
    }
  }
  d->count = 0;
  return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

int driver_run_status(Driver *d) {
  return wait_for(d, start(d, -1));
}

void driver_run(Driver *d) {
  int status = driver_run_status(d);
  if (status) {
    zx_error("%s exited with status %d", d->args[0], status);
  }
}

char *driver_capture(Driver *d) {
  int pipefd[2];
  if (pipe(pipefd)) {
    zx_error("cannot create command output pipe");
  }
  pid_t child = start(d, pipefd[1]);
  close(pipefd[1]);
  char *out = NULL;
  size_t length = 0, capacity = 0;
  char block[4096];
  ssize_t n;
  while ((n = read(pipefd[0], block, sizeof block)) != 0) {
    if (n < 0) {
      if (errno == EINTR) {
        continue;
      }
      zx_error("cannot read command output");
    }
    if (length + (size_t)n + 1 > capacity) {
      capacity = (length + n + 1) * 2;
      out = realloc(out, capacity);
      if (!out) {
        zx_error("out of memory");
      }
    }
    memcpy(out + length, block, n);
    length += n;
  }
  close(pipefd[0]);
  int status = wait_for(d, child);
  if (status) {
    zx_error("%s exited with status %d", d->args[0], status);
  }
  char *text = source_text(&d->arena, out ? out : "", length);
  free(out);
  return text;
}

char *driver_path(Driver *d, const char *directory, const char *name) {
  if (name[0] == '/') {
    return source_text(&d->arena, name, strlen(name));
  }
  size_t a = strlen(directory), b = strlen(name);
  char *out = source_alloc(&d->arena, a + b + 2);
  memcpy(out, directory, a);
  out[a] = '/';
  memcpy(out + a + 1, name, b);
  return out;
}

char *driver_read(Driver *d, const char *file, size_t *length) {
  FILE *in = fopen(file, "rb");
  if (!in) {
    zx_error("cannot read %s", file);
  }
  if (fseek(in, 0, SEEK_END) || ftell(in) < 0) {
    zx_error("cannot size %s", file);
  }
  long n = ftell(in);
  rewind(in);
  char *out = source_alloc(&d->arena, n + 1);
  if (fread(out, 1, n, in) != (size_t)n || fclose(in)) {
    zx_error("cannot read %s", file);
  }
  if (length) {
    *length = n;
  }
  return out;
}

void driver_directory(const char *path) {
  char *copy = strdup(path);
  if (!copy) {
    zx_error("out of memory");
  }
  for (char *p = copy + 1; *p; p++) {
    if (*p == '/') {
      *p = 0;
      if (mkdir(copy, 0755) && errno != EEXIST) {
        zx_error("cannot create %s", copy);
      }
      *p = '/';
    }
  }
  free(copy);
}

void driver_write_image(const ZxProgram *p, const char *file) {
  driver_directory(file);
  FILE *out = fopen(file, "wb");
  if (!out) {
    zx_error("cannot open %s", file);
  }
  CompilerImage image = compiler_image(p, 0);
  if (fwrite(image.data, 1, image.length, out) != image.length || fclose(out)) {
    zx_error("cannot write %s", file);
  }
  free(image.data);
}

/* Find ownership even for standalone modules without package dependencies. */
const char *driver_project(Driver *d, const char *directory) {
  char *resolved = realpath(directory, NULL);
  if (!resolved) {
    zx_error("cannot resolve project directory %s", directory);
  }
  char *path = source_text(&d->arena, resolved, strlen(resolved));
  free(resolved);
  const char *original = source_text(&d->arena, path, strlen(path));
  for (;;) {
    if (!access(driver_path(d, path, "ziran.toml"), F_OK) ||
        !access(driver_path(d, path, ".git"), F_OK)) {
      return path;
    }
    char *slash = strrchr(path, '/');
    if (!slash || slash == path) {
      return original;
    }
    *slash = 0;
  }
}

static int remove_build_member(const char *path, const struct stat *status, int type,
                               struct FTW *walk) {
  (void)status;
  (void)type;
  (void)walk;
  return remove(path);
}

void driver_remove_build(const char *path) {
  struct stat status;
  if (lstat(path, &status)) {
    if (errno == ENOENT) {
      return;
    }
    zx_error("cannot inspect build path %s: %s", path, strerror(errno));
  }
  if (nftw(path, remove_build_member, 16, FTW_DEPTH | FTW_PHYS)) {
    zx_error("cannot remove build path %s: %s", path, strerror(errno));
  }
}

char *driver_build_scratch(Driver *d) {
  const char *project = d->project_root ? d->project_root : d->root;
  const char *cache = package_project_cache(&d->arena, project);
  char *scratch = driver_path(d, cache, "build/operation-XXXXXX");
  driver_directory(scratch);
  if (!mkdtemp(scratch)) {
    zx_error("cannot create build cache %s: %s", scratch, strerror(errno));
  }
  return scratch;
}
