#ifndef ZIRAN_STDLIB_H
#define ZIRAN_STDLIB_H

#include <stddef.h>

void *__c_malloc(size_t);
void *__c_calloc(size_t, size_t);
void *__c_realloc(void *, size_t);
void __c_free(void *);

static inline void *malloc(size_t size) {
  return __c_malloc(size);
}

static inline void *calloc(size_t count, size_t size) {
  return __c_calloc(count, size);
}

static inline void *realloc(void *pointer, size_t size) {
  return __c_realloc(pointer, size);
}

static inline void free(void *pointer) {
  __c_free(pointer);
}

static inline int abs(int value) {
  return value < 0 ? -value : value;
}

static inline long labs(long value) {
  return value < 0 ? -value : value;
}

#include <__multibyte.h>
#define MB_CUR_MAX 4
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1

static inline int mbtowc(wchar_t *out, const char *s, size_t n) {
  if (!s) {
    return 0;
  }
  mbstate_t state = {0};
  size_t k = mbrtowc(out, s, n, &state);
  return k > 4 ? -1 : (int)k;
}

static inline int mblen(const char *s, size_t n) {
  return mbtowc(NULL, s, n);
}

static inline int wctomb(char *s, wchar_t c) {
  return s ? (int)wcrtomb(s, c, NULL) : 0;
}

static inline size_t mbstowcs(wchar_t *dst, const char *s, size_t n) {
  mbstate_t state = {0};
  return mbsrtowcs(dst, &s, n, &state);
}

static inline size_t wcstombs(char *dst, const wchar_t *s, size_t n) {
  return wcsrtombs(dst, &s, n, NULL);
}

#define RAND_MAX 32767
static unsigned __rand_seed = 1;

static inline void srand(unsigned seed) {
  __rand_seed = seed;
}

static inline int rand(void) {
  __rand_seed = __rand_seed * 1103515245U + 12345U;
  return (__rand_seed >> 16) & RAND_MAX;
}

typedef struct {
  int quot, rem;
} div_t;

typedef struct {
  long quot, rem;
} ldiv_t;

static inline div_t div(int a, int b) {
  div_t result = {a / b, a % b};
  return result;
}

static inline ldiv_t ldiv(long a, long b) {
  ldiv_t result = {a / b, a % b};
  return result;
}

static inline void *bsearch(const void *key, const void *base, size_t count,
                            size_t size, int (*compare)(const void *, const void *)) {
  const unsigned char *start = base;
  while (count) {
    size_t middle = count / 2;
    const unsigned char *p = start + middle * size;
    int order = compare(key, p);
    if (!order) {
      return (void *)p;
    }
    if (order < 0) {
      count = middle;
    } else {
      start = p + size;
      count -= middle + 1;
    }
  }
  return NULL;
}

/* Shell sort uses no extra allocation or recursive stack. */
static inline void qsort(void *base, size_t count, size_t size,
                         int (*compare)(const void *, const void *)) {
  unsigned char *data = base;
  for (size_t gap = count / 2; gap; gap /= 2) {
    for (size_t i = gap; i < count; i++) {
      for (size_t j = i; j >= gap; j -= gap) {
        unsigned char *a = data + (j - gap) * size, *b = data + j * size;
        if (compare(a, b) <= 0) {
          break;
        }
        for (size_t k = 0; k < size; k++) {
          unsigned char tmp = a[k];
          a[k] = b[k];
          b[k] = tmp;
        }
      }
    }
  }
}

#define __unit char
#define __convert(name) str##name
#include <__strto.h>

static inline double atof(const char *s) {
  return strtod(s, NULL);
}

static inline int atoi(const char *s) {
  return (int)strtol(s, NULL, 10);
}

static inline long atol(const char *s) {
  return strtol(s, NULL, 10);
}

static inline long long atoll(const char *s) {
  return strtoll(s, NULL, 10);
}

static inline long long llabs(long long x) {
  return x < 0 ? -x : x;
}

typedef struct {
  long long quot, rem;
} lldiv_t;

static inline lldiv_t lldiv(long long a, long long b) {
  lldiv_t result = {a / b, a % b};
  return result;
}

#include <ziran_value.h>
void __zxv_c_terminate(int, int);
zx_value __zxv_c_environment(zx_value);
int __zxv_c_system(zx_value);

/* The registration stack is shared across all C units in this image. */
typedef void (*__c_exit_callback)(void);
__c_exit_callback __c_exit_callbacks[32];
unsigned __c_exit_count;

static inline int atexit(__c_exit_callback f) {
  if (!f || __c_exit_count >= 32) {
    return -1;
  }
  __c_exit_callbacks[__c_exit_count++] = f;
  return 0;
}

static inline void __c_run_exit_handlers(void) {
  while (__c_exit_count) {
    __c_exit_callback f = __c_exit_callbacks[--__c_exit_count];
    f();
  }
}

static inline void exit(int status) {
  __c_run_exit_handlers();
  __zxv_c_terminate(status, 0);
}

static inline void _Exit(int status) {
  __zxv_c_terminate(status, 1);
}

static inline void abort(void) {
  __zxv_c_terminate(EXIT_FAILURE, 2);
}

static inline int system(const char *command) {
  return __zxv_c_system(command ? zxv_string(command) : zxv_null());
}

static inline char *getenv(const char *name) {
  static char *buffer;
  zx_value value = __zxv_c_environment(zxv_string(name));
  if (!zxv_is_string(value)) {
    return NULL;
  }
  size_t count = (size_t)zxv_length(value);
  if (count > ((size_t)-1 - 1) / 3) {
    return NULL;
  }
  char *next = realloc(buffer, 3 * count + 1);
  if (!next) {
    return NULL;
  }
  buffer = next;
  size_t n = 0;
  for (size_t i = 0; i < count; i++) {
    int code = (int)zxv_char_code(value, i);
    if (code >= 0xd800 && code < 0xdc00 && i + 1 < count) {
      int low = (int)zxv_char_code(value, i + 1);
      if (low >= 0xdc00 && low < 0xe000) {
        code = (code - 0xd800) * 1024 + low - 0xdc00 + 0x10000;
        i++;
      }
    }
    if (code >= 0xd800 && code < 0xe000) {
      code = 0xfffd;
    }
    n += wcrtomb(buffer + n, code, NULL);
  }
  buffer[n] = 0;
  return buffer;
}
#endif
