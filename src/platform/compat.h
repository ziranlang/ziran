#ifndef ZIRAN_PLATFORM_COMPAT_H
#define ZIRAN_PLATFORM_COMPAT_H

/* C library pieces the compiler uses that a Windows (MinGW-w64) host lacks.
   POSIX hosts only get O_BINARY as 0; everything else is Windows-only. */

#include <fcntl.h>

/* Files opened with open() hold binary data; Windows would translate CRLF. */
#ifndef O_BINARY
#define O_BINARY 0
#endif

#ifdef _WIN32
#include <direct.h>
#include <errno.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif
#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif
#ifndef O_NONBLOCK
#define O_NONBLOCK 0
#endif
#ifndef S_ISLNK
#define S_ISLNK(mode) 0
#endif

/* The C runtime neither reports symbolic links nor takes directory modes. */
#define lstat stat
#define mkdir(path, mode) _mkdir(path)

struct utsname {
  char sysname[65];
  char nodename[65];
  char release[65];
  char version[65];
  char machine[65];
};

static inline int zx_compat_uname(struct utsname *host) {
  memset(host, 0, sizeof *host);
  strcpy(host->sysname, "Windows");
#if defined(__aarch64__) || defined(_M_ARM64)
  strcpy(host->machine, "aarch64");
#else
  strcpy(host->machine, "x86_64");
#endif
  return 0;
}

/* The C runtime reports every file as owned by user 0. */
static inline int zx_compat_geteuid(void) {
  return 0;
}

/* Windows keeps no POSIX mode bits beyond read-only. */
static inline int zx_compat_fchmod(int fd, int mode) {
  (void)fd;
  (void)mode;
  return 0;
}

static inline int zx_compat_setenv(const char *name, const char *value, int overwrite) {
  if (!overwrite && getenv(name)) {
    return 0;
  }
  return _putenv_s(name, value) ? -1 : 0;
}

/* An empty value removes the variable. */
static inline int zx_compat_unsetenv(const char *name) {
  return _putenv_s(name, "") ? -1 : 0;
}

static inline char *zx_compat_strsep(char **text, const char *separators) {
  char *start = *text;
  if (!start) {
    return NULL;
  }
  char *end = start + strcspn(start, separators);
  if (*end) {
    *end = 0;
    *text = end + 1;
  } else {
    *text = NULL;
  }
  return start;
}

static inline ssize_t zx_compat_getline(char **line, size_t *capacity, FILE *in) {
  if (!line || !capacity || !in) {
    errno = EINVAL;
    return -1;
  }
  size_t length = 0;
  int c;
  while ((c = getc(in)) != EOF) {
    if (length + 2 > *capacity || !*line) {
      size_t next = *capacity > 64 ? *capacity * 2 : 128;
      char *grown = realloc(*line, next);
      if (!grown) {
        errno = ENOMEM;
        return -1;
      }
      *line = grown;
      *capacity = next;
    }
    (*line)[length++] = (char)c;
    if (c == '\n') {
      break;
    }
  }
  if (!length) {
    return -1;
  }
  (*line)[length] = 0;
  return (ssize_t)length;
}

#define uname zx_compat_uname
#define geteuid zx_compat_geteuid
#define fchmod zx_compat_fchmod
#define setenv zx_compat_setenv
#define unsetenv zx_compat_unsetenv
#define strsep zx_compat_strsep
#define getline zx_compat_getline
#endif

#endif
