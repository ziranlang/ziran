#ifndef ZIRAN_CACHE_RETENTION_H
#define ZIRAN_CACHE_RETENTION_H
/* Shared native policy for the compiler and its bootstrap helper. */
#ifndef _WIN32
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef CACHE_HIGH
#define CACHE_HIGH (UINT64_C(8) << 30)
#define CACHE_LOW (UINT64_C(6) << 30)
#endif
#ifndef CACHE_COMPILER_NAME
#define CACHE_COMPILER_NAME "ziran-compile"
#endif
#ifndef CACHE_BOOTSTRAP_NAME
#define CACHE_BOOTSTRAP_NAME "compiler-cache.py"
#endif
#ifndef CACHE_TRANSLATOR_NAME
#define CACHE_TRANSLATOR_NAME "zx2c"
#endif
static int cache_lease = -1, cache_root = -1;
static uint64_t cache_reserve = UINT64_C(10) << 30;
static const char *cache_status = "cache unavailable";
static uint64_t cache_before, cache_after;
static int cache_force;

static int cache_pressure(void) {
  struct statvfs fs;
  return !fstatvfs(cache_root, &fs) &&
         (uint64_t)fs.f_bavail * fs.f_frsize < cache_reserve;
}

static int cache_owned(const struct stat *s) {
  return s->st_uid == getuid() && !(s->st_mode & 0022);
}

static int cache_directory_at(int fd, const char *name) {
  int child = openat(fd, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  struct stat st;
  if (child >= 0 && (fstat(child, &st) || !cache_owned(&st))) {
    close(child);
    return -1;
  }
  return child;
}

static int cache_hash(const char *name) {
  if (strlen(name) != 64) {
    return 0;
  }
  return strspn(name, "0123456789abcdef") == 64;
}

static int cache_entry_name(const char *name, int kind) {
  if (!kind) {
    return 1;
  }
  if (kind == 1) {
    return cache_hash(name);
  }
  if (kind == 3 && !strncmp(name, "aot-", 4)) {
    name += 4;
  }
  size_t n = strlen(name);
  if (n < 64 || strspn(name, "0123456789abcdef") != 64) {
    return 0;
  }
  const char *suffix = name + 64;
  return kind == 2   ? (!strcmp(suffix, ".meta") || !strcmp(suffix, ".cmeta") ||
                      !strcmp(suffix, ".exe") || !strcmp(suffix, ".zfc") ||
                      !strcmp(suffix, ".zcc"))
         : kind == 4 ? !strcmp(suffix, ".zo")
                     : (!strcmp(suffix, ".so") || !strcmp(suffix, ".so.sha256") ||
                        !strcmp(suffix, ".lock"));
}

/* Count, then stream eligible old files until the low watermark is reached.
 * Memory stays bounded even for directories with millions of entries. */
static uint64_t cache_walk(int fd, int depth, uint64_t *remaining, time_t cutoff,
                           int kind) {
  DIR *dir = fdopendir(openat(fd, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
  if (!dir) {
    return 0;
  }
  uint64_t total = 0;
  struct dirent *entry;
  while ((entry = readdir(dir))) {
    if (remaining && *remaining <= CACHE_LOW && !cache_pressure()) {
      break;
    }
    if (entry->d_name[0] == '.' || !cache_entry_name(entry->d_name, kind)) {
      continue;
    }
    struct stat st;
    if (fstatat(fd, entry->d_name, &st, AT_SYMLINK_NOFOLLOW) || !cache_owned(&st)) {
      continue;
    }
    if (S_ISDIR(st.st_mode) && depth < 16) {
      int child = cache_directory_at(fd, entry->d_name);
      if (child >= 0) {
        total += cache_walk(child, depth + 1, remaining, cutoff, 0);
        close(child);
        if (remaining) {
          unlinkat(fd, entry->d_name, AT_REMOVEDIR);
        }
      }
    } else if (kind != 1 && S_ISREG(st.st_mode) && st.st_nlink == 1) {
      uint64_t bytes = (uint64_t)st.st_blocks * 512;
      total += bytes;
      size_t n = strlen(entry->d_name);
      int lock = !strcmp(entry->d_name, "lock") ||
                 (n >= 5 && !strcmp(entry->d_name + n - 5, ".lock"));
      if (remaining && (*remaining > CACHE_LOW || cache_pressure()) && !lock &&
          st.st_mtime < cutoff && st.st_atime < cutoff &&
          !unlinkat(fd, entry->d_name, 0)) {
        *remaining = bytes > *remaining ? 0 : *remaining - bytes;
      }
    }
  }
  closedir(dir);
  return total;
}

static uint64_t cache_trees(uint64_t *remaining, time_t cutoff) {
  const char *flat[] = {"artifacts", "frontend", "native", "objects"};
  uint64_t total = 0;
  for (size_t i = 0; i < sizeof flat / sizeof *flat; ++i) {
    int fd = cache_directory_at(cache_root, flat[i]);
    if (fd >= 0) {
      total += cache_walk(fd, 0, remaining, cutoff, (int)i + 1);
      close(fd);
    }
  }
  int projects = cache_directory_at(cache_root, "projects");
  DIR *dir = projects >= 0 ? fdopendir(dup(projects)) : NULL;
  if (dir) {
    struct dirent *entry;
    while ((entry = readdir(dir))) {
      if (!cache_hash(entry->d_name)) {
        continue;
      }
      int project = cache_directory_at(projects, entry->d_name);
      if (project < 0) {
        continue;
      }
      const char *names[] = {"compiler", "zx2c", "build", "web-artifacts"};
      for (size_t i = 0; i < sizeof names / sizeof *names; ++i) {
        int fd = cache_directory_at(project, names[i]);
        if (fd >= 0) {
          total += cache_walk(fd, 0, remaining, cutoff, 0);
          close(fd);
        }
      }
      close(project);
    }
    closedir(dir);
  }
  if (projects >= 0) {
    close(projects);
  }
  return total;
}

/* Older binaries do not carry our lease. Defer while any same-owner compiler
 * or build helper lacks its descriptor. Do not stop or signal those jobs. */
static int cache_same_root(const char *pid) {
  char path[4096], environment[65536];
  snprintf(path, sizeof path, "/proc/%s/environ", pid);
  FILE *file = fopen(path, "rb");
  if (!file) {
    return errno != ENOENT;
  }
  size_t length = fread(environment, 1, sizeof environment - 1, file);
  fclose(file);
  environment[length] = 0;
  const char *home = NULL, *xdg = NULL;
  for (size_t i = 0; i < length;) {
    const char *value = environment + i;
    size_t n = strlen(value);
    if (i + n >= length) {
      break;
    }
    if (!strncmp(value, "HOME=", 5)) {
      home = value + 5;
    }
    if (!strncmp(value, "XDG_CACHE_HOME=", 15)) {
      xdg = value + 15;
    }
    i += n + 1;
  }
  if (xdg && xdg[0] == '/') {
    snprintf(path, sizeof path, "%s/ziran", xdg);
  } else if (home && home[0] == '/') {
    snprintf(path, sizeof path, "%s/.cache/ziran", home);
  } else {
    return 1;
  }
  struct stat theirs, ours;
  if (stat(path, &theirs)) {
    return errno != ENOENT;
  }
  return fstat(cache_root, &ours) ||
         (theirs.st_dev == ours.st_dev && theirs.st_ino == ours.st_ino);
}

static int cache_legacy_jobs(const struct stat *lock) {
#ifdef __linux__
  DIR *proc = opendir("/proc");
  if (!proc) {
    return 1;
  }
  struct dirent *entry;
  int busy = 0;
  while (!busy && (entry = readdir(proc))) {
    if (entry->d_name[0] < '0' || entry->d_name[0] > '9' ||
        (pid_t)strtol(entry->d_name, NULL, 10) == getpid()) {
      continue;
    }
    char path[512], cmd[65536];
    snprintf(path, sizeof path, "/proc/%s/cmdline", entry->d_name);
    struct stat st;
    if (stat(path, &st)) {
      continue;
    }
    if (st.st_uid != getuid()) {
      /* Linux changes proc-file ownership for non-dumpable processes. Their
       * real UID remains in status; do not mistake our legacy jobs for root. */
      char status_path[512], line[512];
      snprintf(status_path, sizeof status_path, "/proc/%s/status", entry->d_name);
      FILE *status = fopen(status_path, "r");
      unsigned long uid = (unsigned long)-1;
      if (status) {
        while (fgets(line, sizeof line, status)) {
          if (sscanf(line, "Uid: %lu", &uid) == 1) {
            break;
          }
        }
        fclose(status);
      }
      if (uid != getuid()) {
        continue;
      }
    }
    FILE *file = fopen(path, "rb");
    if (!file) {
      continue;
    }
    size_t n = fread(cmd, 1, sizeof cmd - 1, file);
    fclose(file);
    cmd[n] = 0;
    const char *exe = strrchr(cmd, '/');
    exe = exe ? exe + 1 : cmd;
    int compiler =
        !strcmp(exe, CACHE_COMPILER_NAME) || !strcmp(exe, CACHE_TRANSLATOR_NAME);
    size_t first = strlen(cmd) + 1;
    if (!compiler && first < n && strstr(exe, "python")) {
      const char *script = strrchr(cmd + first, '/');
      script = script ? script + 1 : cmd + first;
      compiler = !strcmp(script, CACHE_BOOTSTRAP_NAME);
    }
    if (!compiler || !cache_same_root(entry->d_name)) {
      continue;
    }
    snprintf(path, sizeof path, "/proc/%s/fd", entry->d_name);
    DIR *fds = opendir(path);
    int leased = 0;
    if (fds) {
      struct dirent *fd;
      while ((fd = readdir(fds))) {
        if (!fstatat(dirfd(fds), fd->d_name, &st, 0) && st.st_dev == lock->st_dev &&
            st.st_ino == lock->st_ino) {
          leased = 1;
          break;
        }
      }
      closedir(fds);
    }
    busy = !leased;
  }
  closedir(proc);
  return busy;
#else
  (void)lock;
  return 1;
#endif
}

static void cache_maintain(void) {
  if (cache_root < 0) {
    return;
  }
  int fd = openat(cache_root, ".retention.lock", O_RDWR | O_NOFOLLOW | O_CLOEXEC);
  if (fd < 0) {
    return;
  }
  if (!flock(fd, LOCK_EX | LOCK_NB)) {
    struct stat st, lock;
    time_t now = time(NULL);
    if (!cache_before) {
      cache_status = "scan interval";
    }
    if (!fstat(fd, &lock) &&
        (fstatat(cache_root, ".retention-scan", &st, AT_SYMLINK_NOFOLLOW) ||
         now - st.st_mtime >= 300 || cache_pressure() || cache_force)) {
      if (cache_legacy_jobs(&lock)) {
        cache_status = "deferred: legacy compiler or unknown process cache";
        close(fd);
        return;
      }
      uint64_t bytes = cache_trees(NULL, now - 3600);
      cache_before = bytes;
      if (bytes > CACHE_HIGH || cache_pressure()) {
        cache_trees(&bytes, now - 3600);
      }
      cache_after = bytes;
      cache_status =
          bytes < cache_before ? "trimmed" : "scanned: protected or within budget";
      int stamp = openat(cache_root, ".retention-scan",
                         O_CREAT | O_WRONLY | O_NOFOLLOW | O_CLOEXEC, 0600);
      if (stamp >= 0) {
        if (!fstat(stamp, &st) && S_ISREG(st.st_mode) && st.st_nlink == 1 &&
            cache_owned(&st)) {
          futimens(stamp, NULL);
        }
        close(stamp);
      }
    }
  } else {
    cache_status = "deferred: active cache lease";
  }
  close(fd);
}

static void cache_finish(void) {
  if (cache_lease >= 0) {
    close(cache_lease);
    cache_lease = -1;
  }
  cache_maintain();
  if (cache_root >= 0) {
    close(cache_root);
    cache_root = -1;
  }
}

static void cache_begin(void) {
  const char *reserve = getenv("ZIRAN_CACHE_RESERVE_GIB");
  if (reserve && *reserve) {
    char *end;
    unsigned long long value = strtoull(reserve, &end, 10);
    if (*end || value > 1048576) {
      fputs("ziran: invalid ZIRAN_CACHE_RESERVE_GIB\n", stderr);
      exit(1);
    }
    cache_reserve = (uint64_t)value << 30;
  }
  const char *home = getenv("XDG_CACHE_HOME");
  char path[4096];
  if (!home || home[0] != '/') {
    home = getenv("HOME");
    if (!home || home[0] != '/' ||
        snprintf(path, sizeof path, "%s/.cache", home) >= (int)sizeof path) {
      return;
    }
    home = path;
  }
  mkdir(home, 0700);
  int base = open(home, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  if (base < 0) {
    fputs("ziran: cannot open compiler cache home\n", stderr);
    exit(1);
  }
  mkdirat(base, "ziran", 0700);
  cache_root = cache_directory_at(base, "ziran");
  close(base);
  if (cache_root < 0) {
    fputs("ziran: compiler cache directory has invalid ownership or permissions\n",
          stderr);
    exit(1);
  }
  cache_lease =
      openat(cache_root, ".retention.lock", O_CREAT | O_RDWR | O_NOFOLLOW, 0600);
  struct stat st;
  if (cache_lease < 0 || fstat(cache_lease, &st) || !cache_owned(&st) ||
      !S_ISREG(st.st_mode) || st.st_nlink != 1) {
    fputs("ziran: cannot acquire compiler cache lease\n", stderr);
    exit(1);
  }
  /* Maintenance before taking our lease also covers paths that exec a runner. */
  cache_maintain();
  if (flock(cache_lease, LOCK_SH)) {
    fputs("ziran: cannot acquire compiler cache lease\n", stderr);
    exit(1);
  }
  /* Inherited across exec, including the native runner. */
  atexit(cache_finish);
}
#else
static void cache_begin(void) {
}
#endif
#endif
