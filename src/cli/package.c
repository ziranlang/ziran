#define _GNU_SOURCE

#include <errno.h>
#include <ftw.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "package.h"

/* The packaging tools share the runtime bundle reader; every program that
 * links bundle_read.c provides bundle_fatal with its own message prefix. */

PkgBundle *pkg_load(const char *path) {
  static unsigned char buffer[512 * 1024 + 1];
  FILE *file = fopen(path, "rb");
  if (!file) {
    bundle_fatal("%s: %s", path, strerror(errno));
  }
  size_t len = fread(buffer, 1, sizeof buffer, file);
  int bad = ferror(file);
  fclose(file);
  if (bad || len >= sizeof buffer) {
    bundle_fatal("cannot read bundle or bundle exceeds the 512 KiB Ziran limit");
  }
  PkgBundle *pkg = calloc(1, sizeof *pkg);
  if (!pkg) {
    bundle_fatal("out of memory");
  }
  if (bundle_read_memory(&pkg->b, buffer, len)) {
    bundle_fatal("invalid or unsupported Ziran bundle (expected version %d)",
                 ZX_APP_VERSION);
  }
  pkg->data = malloc(len ? len : 1);
  if (!pkg->data) {
    bundle_fatal("out of memory");
  }
  memcpy(pkg->data, buffer, len);
  pkg->len = len;
  return pkg;
}

const char *pkg_meta(const Bundle *b, const char *key) {
  for (int i = 0; i < b->nmeta; i++) {
    if (!strcmp(b->meta[i].key, key)) {
      return b->meta[i].value;
    }
  }
  return NULL;
}

const char *pkg_require(const Bundle *b, const char *key) {
  const char *value = pkg_meta(b, key);
  if (!value || !*value) {
    bundle_fatal("missing required metadata: %s", key);
  }
  return value;
}

const Asset *pkg_asset(const Bundle *b, int id) {
  for (int i = 0; i < b->nasset; i++) {
    if (b->asset[i].id == id) {
      return &b->asset[i];
    }
  }
  return NULL;
}

const char *asset_extension(int format) {
  switch (format) {
  case IMAGE_PNG:
    return "png";
  case IMAGE_JPEG:
    return "jpg";
  case IMAGE_WEBP:
    return "webp";
  }
  bundle_fatal("unsupported embedded image format %d", format);
  return NULL;
}

void pkg_write(const char *path, const void *data, size_t len, int mode) {
  FILE *file = fopen(path, "wb");
  if (!file) {
    bundle_fatal("cannot write %s: %s", path, strerror(errno));
  }
  if (len && fwrite(data, 1, len, file) != len) {
    bundle_fatal("cannot write %s", path);
  }
  if (fclose(file)) {
    bundle_fatal("cannot write %s: %s", path, strerror(errno));
  }
  if (chmod(path, mode)) {
    bundle_fatal("cannot chmod %s: %s", path, strerror(errno));
  }
}

void pkg_copy(const char *from, const char *to, int mode) {
  FILE *in = fopen(from, "rb");
  if (!in) {
    bundle_fatal("cannot read %s: %s", from, strerror(errno));
  }
  static unsigned char buffer[512 * 1024];
  size_t len = fread(buffer, 1, sizeof buffer, in);
  int bad = ferror(in) || fgetc(in) != EOF;
  fclose(in);
  if (bad) {
    bundle_fatal("cannot read %s", from);
  }
  pkg_write(to, buffer, len, mode);
}

void pkg_mkdir_p(const char *path) {
  char tmp[4096];
  snprintf(tmp, sizeof tmp, "%s", path);
  for (char *p = tmp + 1; *p; p++) {
    if (*p != '/') {
      continue;
    }
    *p = 0;
    if (mkdir(tmp, 0755) && errno != EEXIST) {
      bundle_fatal("cannot mkdir %s: %s", tmp, strerror(errno));
    }
    *p = '/';
  }
  if (mkdir(tmp, 0755) && errno != EEXIST) {
    bundle_fatal("cannot mkdir %s: %s", tmp, strerror(errno));
  }
}

char *pkg_temp_dir(const char *prefix) {
  const char *tmp = getenv("TMPDIR");
  if (!tmp || !*tmp) {
    tmp = "/tmp";
  }
  char pattern[4096];
  snprintf(pattern, sizeof pattern, "%s/%s-XXXXXX", tmp, prefix);
  if (!mkdtemp(pattern)) {
    bundle_fatal("cannot create temporary directory: %s", strerror(errno));
  }
  char *dir = strdup(pattern);
  if (!dir) {
    bundle_fatal("out of memory");
  }
  return dir;
}

static int remove_callback(const char *path, const struct stat *st, int flags,
                           struct FTW *ftw) {
  (void)st;
  (void)ftw;
  return (flags & FTW_DP) ? rmdir(path) : unlink(path);
}

void pkg_remove_tree(const char *path) {
  nftw(path, remove_callback, 64, FTW_DEPTH | FTW_PHYS);
}

char *pkg_path(char *buf, size_t cap, const char *left, const char *right) {
  snprintf(buf, cap, "%s/%s", left, right);
  return buf;
}

void pkg_resolve_output(const char *path, char *abs, size_t cap) {
  char dir[4096];
  const char *slash = strrchr(path, '/');
  if (slash == path) {
    snprintf(dir, sizeof dir, "/");
  } else if (slash) {
    snprintf(dir, sizeof dir, "%.*s", (int)(slash - path), path);
  } else {
    snprintf(dir, sizeof dir, ".");
  }
  if (strcmp(dir, "/")) {
    pkg_mkdir_p(dir);
  }
  char real[4096];
  if (!realpath(dir, real)) {
    bundle_fatal("cannot resolve %s: %s", dir, strerror(errno));
  }
  snprintf(abs, cap, "%s/%s", real, slash ? slash + 1 : path);
}

int pkg_have_command(const char *name) {
  if (strchr(name, '/')) {
    return access(name, X_OK) == 0;
  }
  const char *path = getenv("PATH");
  if (!path || !*path) {
    path = "/usr/bin:/bin";
  }
  const char *p = path;
  for (;;) {
    const char *end = strchr(p, ':');
    size_t n = end ? (size_t)(end - p) : strlen(p);
    if (n) {
      char entry[4096];
      snprintf(entry, sizeof entry, "%.*s/%s", (int)n, p, name);
      if (access(entry, X_OK) == 0) {
        return 1;
      }
    }
    if (!end) {
      return 0;
    }
    p = end + 1;
  }
}

char **pkg_env(const char *key, const char *value, ...) {
  size_t count = 0;
  while (environ[count]) {
    count++;
  }
  va_list ap;
  va_start(ap, value);
  size_t pairs = 0;
  for (const char *k = key; k; k = va_arg(ap, const char *), pairs++) {
    va_arg(ap, const char *);
  }
  va_end(ap);
  char **env = malloc((count + pairs + 1) * sizeof *env);
  if (!env) {
    bundle_fatal("out of memory");
  }
  for (size_t i = 0; i < count; i++) {
    env[i] = environ[i];
  }
  size_t n = count;
  va_start(ap, value);
  const char *k = key, *v = value;
  while (k) {
    size_t klen = strlen(k);
    char *entry = malloc(klen + strlen(v) + 2);
    if (!entry) {
      bundle_fatal("out of memory");
    }
    sprintf(entry, "%s=%s", k, v);
    size_t i = 0;
    for (; i < n; i++) {
      if (!strncmp(env[i], k, klen) && env[i][klen] == '=') {
        env[i] = entry;
        break;
      }
    }
    if (i == n) {
      env[n++] = entry;
    }
    k = va_arg(ap, const char *);
    if (k) {
      v = va_arg(ap, const char *);
    }
  }
  va_end(ap);
  env[n] = NULL;
  return env;
}

static int check_status(int status) {
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

int pkg_run(char *const argv[], char *const envp[]) {
  pid_t pid = fork();
  if (pid < 0) {
    bundle_fatal("cannot fork: %s", strerror(errno));
  }
  if (!pid) {
    execvpe(argv[0], argv, envp);
    fprintf(stderr, "%s: command not found: %s\n", argv[0], strerror(errno));
    _exit(127);
  }
  int status;
  if (waitpid(pid, &status, 0) < 0) {
    bundle_fatal("waitpid: %s", strerror(errno));
  }
  return check_status(status);
}

char *pkg_capture(char *const argv[], int *status, int merge_stderr) {
  int fds[2];
  if (pipe(fds)) {
    bundle_fatal("pipe: %s", strerror(errno));
  }
  pid_t pid = fork();
  if (pid < 0) {
    bundle_fatal("cannot fork: %s", strerror(errno));
  }
  if (!pid) {
    close(fds[0]);
    dup2(fds[1], 1);
    if (merge_stderr) {
      dup2(fds[1], 2);
    }
    close(fds[1]);
    execvpe(argv[0], argv, environ);
    _exit(127);
  }
  close(fds[1]);
  size_t cap = 8192, len = 0;
  char *out = malloc(cap);
  if (!out) {
    bundle_fatal("out of memory");
  }
  for (;;) {
    if (len + 1 >= cap) {
      cap *= 2;
      out = realloc(out, cap);
      if (!out) {
        bundle_fatal("out of memory");
      }
    }
    ssize_t got = read(fds[0], out + len, cap - len - 1);
    if (got < 0) {
      if (errno == EINTR) {
        continue;
      }
      bundle_fatal("read: %s", strerror(errno));
    }
    if (!got) {
      break;
    }
    len += (size_t)got;
  }
  close(fds[0]);
  out[len] = 0;
  int st;
  if (waitpid(pid, &st, 0) < 0) {
    bundle_fatal("waitpid: %s", strerror(errno));
  }
  if (status) {
    *status = check_status(st);
  }
  return out;
}
