#define _GNU_SOURCE
#include "../files.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

size_t host_root_length(const char *path) {
  return path[0] == '/';
}

char *host_realpath(const char *path) {
  return realpath(path, NULL);
}

char *host_home(void) {
  const char *home = getenv("HOME");
  return home && host_absolute(home) ? strdup(home) : NULL;
}

static char *user_directory(const char *key, const char *suffix) {
  const char *value = getenv(key);
  if (value && host_absolute(value)) {
    return strdup(value);
  }
  char *home = host_home();
  if (!home) {
    return NULL;
  }
  size_t size = strlen(home) + strlen(suffix) + 2;
  char *path = malloc(size);
  if (path) {
    snprintf(path, size, "%s/%s", home, suffix);
  }
  free(home);
  return path;
}

char *host_cache_home(void) {
  return user_directory("XDG_CACHE_HOME", ".cache");
}

char *host_config_home(void) {
  return user_directory("XDG_CONFIG_HOME", ".config");
}

int host_stat(const char *path, int follow, HostFileInfo *info) {
  struct stat st;
  if (follow ? stat(path, &st) : lstat(path, &st)) {
    return -1;
  }
  info->kind = S_ISREG(st.st_mode)   ? HOST_FILE
               : S_ISDIR(st.st_mode) ? HOST_DIRECTORY
               : S_ISLNK(st.st_mode) ? HOST_LINK
                                     : HOST_OTHER;
  info->size = st.st_size;
  info->device = st.st_dev;
  info->inode = st.st_ino;
#ifdef __APPLE__
  struct timespec changed = st.st_ctimespec;
#else
  struct timespec changed = st.st_ctim;
#endif
  info->changed_ns = (int64_t)changed.tv_sec * 1000000000 + changed.tv_nsec;
  return 0;
}

int host_readable(const char *path) {
  return !access(path, R_OK);
}

int host_writable_directory(const char *path) {
  return !access(path, W_OK | X_OK);
}

int host_private_directory(const char *path) {
  struct stat st;
  return !lstat(path, &st) && S_ISDIR(st.st_mode) && st.st_uid == geteuid() &&
         !(st.st_mode & 022);
}

int host_same_mount(const char *left, const char *right) {
#ifdef STATX_MNT_ID
  struct statx a, b;
  if (!statx(AT_FDCWD, left, 0, STATX_MNT_ID, &a) &&
      !statx(AT_FDCWD, right, 0, STATX_MNT_ID, &b) &&
      (a.stx_mask & b.stx_mask & STATX_MNT_ID)) {
    return a.stx_mnt_id == b.stx_mnt_id;
  }
#endif
  struct stat first, second;
  return !stat(left, &first) && !stat(right, &second) && first.st_dev == second.st_dev;
}

FILE *host_fopen(const char *path, const char *mode) {
  return fopen(path, mode);
}

FILE *host_tmpfile(void) {
  FILE *file = tmpfile();
  if (file && fcntl(fileno(file), F_SETFD, FD_CLOEXEC)) {
    fclose(file);
    return NULL;
  }
  return file;
}

const char *host_map_regular(const char *path, size_t *length) {
  int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
  if (fd < 0) {
    return NULL;
  }
  struct stat st;
  const char *bytes = NULL;
  if (!fstat(fd, &st)) {
    if (S_ISREG(st.st_mode) && st.st_size >= 0 && (uint64_t)st.st_size < SIZE_MAX) {
      *length = (size_t)st.st_size;
      bytes = *length ? mmap(NULL, *length, PROT_READ, MAP_PRIVATE, fd, 0) : "";
    } else {
      errno = EINVAL;
    }
  }
  close(fd);
  return bytes == MAP_FAILED ? NULL : bytes;
}

void host_unmap(const char *bytes, size_t length) {
  if (length) {
    munmap((void *)bytes, length);
  }
}

struct HostLock {
  int fd;
};

HostLock *host_lock(const char *path, int directory, int exclusive) {
  HostLock *lock = malloc(sizeof *lock);
  if (!lock) {
    return NULL;
  }
  int flags = directory ? O_DIRECTORY | O_RDONLY : O_CREAT | O_RDWR | O_NOFOLLOW;
  lock->fd = open(path, flags | O_CLOEXEC, 0600);
  if (lock->fd < 0 || flock(lock->fd, exclusive ? LOCK_EX : LOCK_SH)) {
    host_unlock(lock);
    return NULL;
  }
  return lock;
}

void host_unlock(HostLock *lock) {
  if (lock && lock->fd >= 0) {
    close(lock->fd);
  }
  free(lock);
}

FILE *host_temp_file(char *pattern) {
  int fd = mkstemp(pattern);
  if (fd < 0) {
    return NULL;
  }
  FILE *file = fdopen(fd, "wb+");
  if (!file) {
    close(fd);
    unlink(pattern);
  }
  return file;
}

int host_temp_dir(char *pattern) {
  return mkdtemp(pattern) ? 0 : -1;
}

int host_mkdir(const char *path, int mode) {
  return mkdir(path, mode);
}

int host_unlink(const char *path) {
  return unlink(path);
}

int host_rmdir(const char *path) {
  return rmdir(path);
}

int host_rename(const char *from, const char *to) {
  return rename(from, to);
}

int host_executable(const char *path) {
  return chmod(path, 0755);
}

int host_copy(const char *from, const char *to, int preserve_mode) {
  int same = host_same_file(from, to);
  if (same) {
    if (same > 0) {
      errno = EINVAL;
    }
    return -1;
  }
  FILE *in = fopen(from, "rb");
  if (!in) {
    return -1;
  }
  FILE *out = fopen(to, "wb");
  if (!out) {
    fclose(in);
    return -1;
  }
  char buffer[65536];
  size_t count;
  int failed = 0;
  while ((count = fread(buffer, 1, sizeof buffer, in))) {
    if (fwrite(buffer, 1, count, out) != count) {
      failed = 1;
      break;
    }
  }
  struct stat st;
  if (ferror(in) || (preserve_mode && (fstat(fileno(in), &st) ||
                                       fchmod(fileno(out), st.st_mode & 0777)))) {
    failed = 1;
  }
  if (fclose(in)) {
    failed = 1;
  }
  return fclose(out) || failed ? -1 : 0;
}

static int include_child(const struct dirent *entry) {
  return strcmp(entry->d_name, ".") && strcmp(entry->d_name, "..");
}

int host_list_kinds(const char *path, char ***names, unsigned char **kinds) {
  struct dirent **entries;
  int count = scandir(path, &entries, include_child, alphasort);
  if (count < 0) {
    return -1;
  }
  char **out = calloc((size_t)count, sizeof *out);
  unsigned char *types = kinds ? calloc((size_t)count, 1) : NULL;
  int failed = count && kinds && !types;
  for (int i = 0; i < count; i++) {
    if (!out || !(out[i] = strdup(entries[i]->d_name))) {
      failed = 1;
    }
#if defined(DT_REG) && defined(DT_LNK) && defined(DT_DIR)
    if (types) {
      unsigned type = entries[i]->d_type;
      types[i] = type == DT_REG   ? HOST_FILE
                 : type == DT_LNK ? HOST_LINK
                 : type == DT_DIR ? HOST_DIRECTORY
                                  : HOST_OTHER;
    }
#endif
    free(entries[i]);
  }
  free(entries);
  if (failed) {
    for (int i = 0; out && i < count; i++) {
      free(out[i]);
    }
    free(types);
    free(out);
    return -1;
  }
  if (kinds) {
    *kinds = types;
  }
  *names = out;
  return count;
}

int host_list(const char *path, char ***names) {
  return host_list_kinds(path, names, NULL);
}

void host_normalize(char *path) {
  (void)path; /* Backslashes are valid filename characters on POSIX. */
}

int host_mode(const char *path, int mode) {
  return chmod(path, mode);
}

static char *executable_path(const char *path) {
  struct stat st;
  return !access(path, X_OK) && !stat(path, &st) && S_ISREG(st.st_mode)
             ? host_realpath(path)
             : NULL;
}

char *host_find_program(const char *command) {
  if (strchr(command, '/')) {
    return executable_path(command);
  }
  const char *path = getenv("PATH");
  if (!path) {
    return NULL;
  }
  char *paths = strdup(path), *cursor = paths, *directory;
  char *resolved = NULL;
  while ((directory = strsep(&cursor, ":"))) {
    char *candidate;
    if (asprintf(&candidate, "%s/%s", *directory ? directory : ".", command) < 0) {
      break;
    }
    resolved = executable_path(candidate);
    free(candidate);
    if (resolved) {
      break;
    }
  }
  free(paths);
  return resolved;
}

int host_same_file(const char *left, const char *right) {
  struct stat a, b;
  if (stat(left, &a) || stat(right, &b)) {
    return errno == ENOENT ? 0 : -1;
  }
  return a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}

char *host_executable_path(void) {
  return host_realpath("/proc/self/exe");
}
