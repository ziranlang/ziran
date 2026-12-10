/* Portable byte and string operations. The compiler lowers these to real
 * in-image helper functions; other facilities are not provided yet. */
#ifndef ZIRAN_STRING_H
#define ZIRAN_STRING_H

#include <stddef.h>

void *memcpy(void *, const void *, size_t);
void *memmove(void *, const void *, size_t);
void *memset(void *, int, size_t);
size_t strlen(const char *);
int strcmp(const char *, const char *);
int strncmp(const char *, const char *, size_t);

#endif
