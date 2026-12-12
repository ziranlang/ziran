#ifndef ZIRAN_STDDEF_H
#define ZIRAN_STDDEF_H

/* The portable ABI uses 32-bit byte offsets within each memory block. */
typedef unsigned int size_t;
typedef int ptrdiff_t;
typedef int wchar_t;

#define NULL ((void *)0)
#define offsetof(type, member) __c_offsetof(type, member)

#endif
