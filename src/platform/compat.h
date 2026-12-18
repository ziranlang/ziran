#ifndef ZIRAN_PLATFORM_COMPAT_H
#define ZIRAN_PLATFORM_COMPAT_H

/* C library pieces that a Windows (MinGW-w64) host lacks.
   POSIX hosts only get O_BINARY as 0; everything else is Windows-only. */

#include <fcntl.h>

/* Files opened with open() hold binary data; Windows would translate CRLF. */
#ifndef O_BINARY
#define O_BINARY 0
#endif

/* The render executor reports a closed queue with the shutdown error the
 * Windows runtime does not name; the aborted-connection error stands in. */
#ifndef ESHUTDOWN
#define ESHUTDOWN ECONNABORTED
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

static inline char *zx_compat_strndup(const char *text, size_t limit) {
  size_t length = strnlen(text, limit);
  char *copy = malloc(length + 1);
  if (copy) {
    memcpy(copy, text, length);
    copy[length] = 0;
  }
  return copy;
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

#define setenv zx_compat_setenv
#define unsetenv zx_compat_unsetenv
#define strndup zx_compat_strndup
#define strsep zx_compat_strsep
#define getline zx_compat_getline
#endif

#endif
