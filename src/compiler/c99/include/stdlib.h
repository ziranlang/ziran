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

#endif
