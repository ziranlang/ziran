#ifndef ZIRAN_STDARG_H
#define ZIRAN_STDARG_H
#include <stddef.h>

typedef unsigned char *va_list;

static inline void *__c_va_next(va_list *list, size_t size) {
  unsigned char *argument = *list;
  *list += (size + 7U) & ~7U;
  return argument;
}

#define va_start(list, last) ((void)((list) = __c_va_base))
#define va_copy(dest, src) ((void)((dest) = (src)))
#define va_arg(list, type) (*(type *)__c_va_next(&(list), sizeof(type)))
#define va_end(list) ((void)((list) = NULL))
#endif
