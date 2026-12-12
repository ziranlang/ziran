#ifndef ZIRAN_STDIO_H
#define ZIRAN_STDIO_H
#include <stddef.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#define EOF (-1)
#define BUFSIZ 4096
#define FOPEN_MAX 16
#define FILENAME_MAX 4096
#define L_tmpnam 24
#define TMP_MAX 2147483647
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define _IOFBF 0
#define _IOLBF 1
#define _IONBF 2

typedef long fpos_t;

/* The portable C file namespace lives in the ZX image. Open streams retain
 * the file independently of its name, so rename and unlink preserve handles.
 * Files in the embedding system require the explicit files service. */
typedef struct __c_file {
  char *name;
  unsigned char *data;
  size_t capacity, length, handles;
  struct __c_file *next;
} __c_file;

__c_file *__c_files;
unsigned __c_temp_serial;

typedef struct {
  int channel, orientation, eof, error;
  __c_file *file;
  size_t position;
  int pushed, has_pushback, readable, writable, append, permanent;
} FILE;

static FILE __c_stdin = {.channel = 1, .permanent = 1};
static FILE __c_stdout = {.channel = 2, .permanent = 1};
static FILE __c_stderr = {.channel = 3, .permanent = 1};
#define stdin (&__c_stdin)
#define stdout (&__c_stdout)
#define stderr (&__c_stderr)
int __zxv_c_stream(int channel, int byte);

static inline __c_file **__c_lookup(const char *path) {
  __c_file **entry = &__c_files;
  while (*entry && strcmp((*entry)->name, path)) {
    entry = &(*entry)->next;
  }
  return entry;
}

static inline void __c_dispose(__c_file *file) {
  if (!file->name && !file->handles) {
    free(file->data);
    free(file);
  }
}

static inline int remove(const char *path) {
  __c_file **entry = __c_lookup(path), *file = *entry;
  if (!file) {
    return -1;
  }
  *entry = file->next;
  free(file->name);
  file->name = NULL;
  file->next = NULL;
  __c_dispose(file);
  return 0;
}

static inline char *__c_file_name(const char *path) {
  size_t n = strlen(path);
  if (!n || n >= FILENAME_MAX) {
    return NULL;
  }
  char *name = malloc(n + 1);
  if (name) {
    memcpy(name, path, n + 1);
  }
  return name;
}

static inline int rename(const char *from, const char *to) {
  __c_file *file = *__c_lookup(from);
  if (!file) {
    return -1;
  }
  if (!strcmp(from, to)) {
    return 0;
  }
  char *name = __c_file_name(to);
  if (!name) {
    return -1;
  }
  if (*__c_lookup(to)) {
    remove(to);
  }
  free(file->name);
  file->name = name;
  return 0;
}

static inline char *tmpnam(char *buffer) {
  static char name[L_tmpnam];
  if (!buffer) {
    buffer = name;
  }
  do {
    if (__c_temp_serial == TMP_MAX) {
      return NULL;
    }
    unsigned value = ++__c_temp_serial;
    memcpy(buffer, "tmp-", 4);
    int i = 4;
    do {
      buffer[i++] = '0' + value % 10;
      value /= 10;
    } while (value);
    buffer[i] = 0;
  } while (*__c_lookup(buffer));
  return buffer;
}

static inline FILE *tmpfile(void) {
  FILE *f = calloc(1, sizeof(FILE));
  if (!f) {
    return NULL;
  }
  f->file = calloc(1, sizeof(__c_file));
  if (!f->file) {
    free(f);
    return NULL;
  }
  f->file->handles = 1;
  f->readable = f->writable = 1;
  return f;
}

static inline FILE *__c_open(const char *path, const char *mode, FILE *f) {
  int operation = *mode++, binary = 0, update = 0;
  if (operation != 'r' && operation != 'w' && operation != 'a') {
    return NULL;
  }
  while (*mode) {
    if (*mode == 'b' && !binary) {
      binary = 1;
    } else if (*mode == '+' && !update) {
      update = 1;
    } else {
      return NULL;
    }
    mode++;
  }
  __c_file *file = *__c_lookup(path);
  if (!file) {
    if (operation == 'r') {
      return NULL;
    }
    file = calloc(1, sizeof(__c_file));
    if (!file) {
      return NULL;
    }
    file->name = __c_file_name(path);
    if (!file->name) {
      free(file);
      return NULL;
    }
    file->next = __c_files;
    __c_files = file;
  }
  if (operation == 'w') {
    file->length = 0;
  }
  file->handles++;
  f->file = file;
  f->readable = update || operation == 'r';
  f->writable = update || operation != 'r';
  f->append = operation == 'a';
  if (f->append && !update) {
    f->position = file->length;
  }
  return f;
}

static inline FILE *fopen(const char *path, const char *mode) {
  FILE *f = calloc(1, sizeof(FILE));
  if (f && !__c_open(path, mode, f)) {
    free(f);
    return NULL;
  }
  return f;
}

static inline int fflush(FILE *f) {
  if (!f) {
    int first = fflush(stdout);
    return fflush(stderr) || first ? EOF : 0;
  }
  if (f->channel > 1 && __zxv_c_stream(f->channel - 1, EOF)) {
    f->error = 1;
    return EOF;
  }
  return 0;
}

static inline int __c_detach(FILE *f) {
  int status = fflush(f);
  if (f->file) {
    f->file->handles--;
    __c_dispose(f->file);
    f->file = NULL;
  }
  f->channel = -1;
  return status;
}

static inline int fclose(FILE *f) {
  int status = __c_detach(f);
  if (!f->permanent) {
    free(f);
  }
  return status;
}

static inline FILE *freopen(const char *path, const char *mode, FILE *f) {
  int permanent = f->permanent;
  __c_detach(f);
  memset(f, 0, sizeof(FILE));
  f->permanent = permanent;
  if (!path || !__c_open(path, mode, f)) {
    f->channel = -1;
    if (!permanent) {
      free(f);
    }
    return NULL;
  }
  return f;
}

static inline int setvbuf(FILE *f, char *buffer, int mode, size_t size) {
  /* These streams have no deferred writes. */
  return mode == _IONBF && f->channel >= 0 ? 0 : -1;
}

static inline void setbuf(FILE *f, char *buffer) {
  setvbuf(f, buffer, buffer ? _IOFBF : _IONBF, BUFSIZ);
}

static inline void clearerr(FILE *f) {
  f->error = 0;
  f->eof = 0;
}

static inline int ferror(FILE *f) {
  return f->error;
}

static inline int feof(FILE *f) {
  return f->eof;
}

static inline int __c_orient(FILE *f, int mode) {
  if (!f->orientation && mode) {
    f->orientation = mode > 0 ? 1 : -1;
  }
  return f->orientation;
}

static inline int __c_write_byte(FILE *f, unsigned char c) {
  if (f->channel) {
    if (f->channel < 2 || __zxv_c_stream(f->channel - 1, c) == EOF) {
      f->error = 1;
      return EOF;
    }
    return c;
  }
  if (!f->writable) {
    f->error = 1;
    return EOF;
  }
  if (f->append) {
    f->position = f->file->length;
  }
  if (f->position >= f->file->capacity) {
    size_t cap = f->file->capacity ? f->file->capacity : 64;
    while (cap <= f->position) {
      if (cap > (size_t)-1 / 2) {
        f->error = 1;
        return EOF;
      }
      cap *= 2;
    }
    unsigned char *data = realloc(f->file->data, cap);
    if (!data) {
      f->error = 1;
      return EOF;
    }
    f->file->data = data;
    f->file->capacity = cap;
  }
  while (f->file->length < f->position) {
    f->file->data[f->file->length++] = 0;
  }
  f->file->data[f->position++] = c;
  if (f->file->length < f->position) {
    f->file->length = f->position;
  }
  return c;
}

static inline int __c_read_byte(FILE *f) {
  if (f->eof) {
    return EOF;
  }
  if (f->channel == 1) {
    int c = __zxv_c_stream(0, 0);
    f->eof = c == EOF;
    return c;
  }
  if (f->channel || !f->readable) {
    f->error = 1;
    return EOF;
  }
  if (f->position >= f->file->length) {
    f->eof = 1;
    return EOF;
  }
  return f->file->data[f->position++];
}

static inline int __c_pushback(int c, FILE *f) {
  if (c == EOF || f->has_pushback) {
    return EOF;
  }
  f->has_pushback = 1;
  f->eof = 0;
  f->pushed = c;
  return c;
}

static inline int fputc(int c, FILE *f) {
  return __c_orient(f, -1) < 0 ? __c_write_byte(f, c) : EOF;
}

static inline int fgetc(FILE *f) {
  if (__c_orient(f, -1) > 0) {
    return EOF;
  }
  if (f->has_pushback) {
    f->has_pushback = 0;
    return f->pushed;
  }
  return __c_read_byte(f);
}

static inline int ungetc(int c, FILE *f) {
  return c == EOF || __c_orient(f, -1) > 0 ? EOF : __c_pushback((unsigned char)c, f);
}

static inline int getc(FILE *f) {
  return fgetc(f);
}

static inline int putc(int c, FILE *f) {
  return fputc(c, f);
}

static inline int getchar(void) {
  return fgetc(stdin);
}

static inline int putchar(int c) {
  return fputc(c, stdout);
}

static inline int fputs(const char *s, FILE *f) {
  while (*s) {
    if (fputc(*s++, f) == EOF) {
      return EOF;
    }
  }
  return 0;
}

static inline int puts(const char *s) {
  return fputs(s, stdout) == EOF ? EOF : putchar('\n');
}

static inline char *fgets(char *s, int n, FILE *f) {
  if (n <= 0) {
    return NULL;
  }
  int count = 0;
  while (count < n - 1) {
    int c = fgetc(f);
    if (c == EOF) {
      if (!count || ferror(f)) {
        return NULL;
      }
      break;
    }
    s[count++] = c;
    if (c == '\n') {
      break;
    }
  }
  s[count] = 0;
  return s;
}

/* Obsolescent C99 function. Callers should use fgets to bound input. */
static inline char *gets(char *s) {
  char *p = s;
  int c;
  while ((c = getchar()) != EOF && c != '\n') {
    *p++ = c;
  }
  if (c == EOF && (p == s || ferror(stdin))) {
    return NULL;
  }
  *p = 0;
  return s;
}

static inline size_t fread(void *dest, size_t size, size_t count, FILE *f) {
  unsigned char *out = dest;
  if (!size) {
    return 0;
  }
  for (size_t i = 0; i < count; i++) {
    for (size_t k = 0; k < size; k++) {
      int c = fgetc(f);
      if (c == EOF) {
        return i;
      }
      *out++ = c;
    }
  }
  return count;
}

static inline size_t fwrite(const void *src, size_t size, size_t count, FILE *f) {
  const unsigned char *in = src;
  if (!size) {
    return 0;
  }
  for (size_t i = 0; i < count; i++) {
    for (size_t k = 0; k < size; k++) {
      if (fputc(*in++, f) == EOF) {
        return i;
      }
    }
  }
  return count;
}

static inline long ftell(FILE *f) {
  return f->channel ? -1L : (long)f->position - f->has_pushback;
}

static inline int fseek(FILE *f, long offset, int origin) {
  if (f->channel || (origin != SEEK_SET && origin != SEEK_CUR && origin != SEEK_END)) {
    return -1;
  }
  long base = origin == SEEK_CUR   ? ftell(f)
              : origin == SEEK_END ? (long)f->file->length
                                   : 0L;
  if (offset < -base || offset > (long)((size_t)-1) - base) {
    return -1;
  }
  f->position = base + offset;
  f->has_pushback = 0;
  f->eof = 0;
  return 0;
}

static inline void rewind(FILE *f) {
  fseek(f, 0, SEEK_SET);
  clearerr(f);
}

static inline int fgetpos(FILE *f, fpos_t *pos) {
  *pos = ftell(f);
  return *pos < 0 ? -1 : 0;
}

static inline int fsetpos(FILE *f, const fpos_t *pos) {
  return fseek(f, *pos, SEEK_SET);
}

static inline void perror(const char *s) {
  int code = errno;
  if (s && *s) {
    fputs(s, stderr);
    fputs(": ", stderr);
  }
  fputs(strerror(code), stderr);
  fputc('\n', stderr);
}

#define __unit char
#define __fmt(name) name
#define __read fgetc
#define __write fputc
#define __unread ungetc
#define __wide_format 0
#include <__format.h>

static inline int vfprintf(FILE *file, const char *fmt, va_list ap) {
  return __print(file, NULL, 0, fmt, ap);
}

static inline int fprintf(FILE *file, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int result = vfprintf(file, fmt, ap);
  va_end(ap);
  return result;
}

static inline int vprintf(const char *fmt, va_list ap) {
  return __print(stdout, NULL, 0, fmt, ap);
}

static inline int printf(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int result = vprintf(fmt, ap);
  va_end(ap);
  return result;
}

static inline int vsprintf(char *buffer, const char *fmt, va_list ap) {
  return __print(NULL, buffer, (size_t)-1, fmt, ap);
}

static inline int sprintf(char *buffer, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int result = vsprintf(buffer, fmt, ap);
  va_end(ap);
  return result;
}

static inline int vsnprintf(char *buffer, size_t size, const char *fmt, va_list ap) {
  return __print(NULL, buffer, size, fmt, ap);
}

static inline int snprintf(char *buffer, size_t size, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int result = vsnprintf(buffer, size, fmt, ap);
  va_end(ap);
  return result;
}

static inline int vfscanf(FILE *file, const char *fmt, va_list ap) {
  return __scan(file, NULL, fmt, ap);
}

static inline int fscanf(FILE *file, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int result = vfscanf(file, fmt, ap);
  va_end(ap);
  return result;
}

static inline int vscanf(const char *fmt, va_list ap) {
  return __scan(stdin, NULL, fmt, ap);
}

static inline int scanf(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int result = vscanf(fmt, ap);
  va_end(ap);
  return result;
}

static inline int vsscanf(const char *buffer, const char *fmt, va_list ap) {
  return __scan(NULL, buffer, fmt, ap);
}

static inline int sscanf(const char *buffer, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int result = vsscanf(buffer, fmt, ap);
  va_end(ap);
  return result;
}
#endif
