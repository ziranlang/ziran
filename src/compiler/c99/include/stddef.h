#ifndef ZIRAN_STDDEF_H
#define ZIRAN_STDDEF_H

/* size_t and ptrdiff_t are 32-bit in the portable target: pointers are
 * byte offsets inside one shared ZX array block, so the 64-bit C widths
 * buy nothing and the 64-bit lowering is a documented limitation. */
typedef unsigned int size_t;
typedef int ptrdiff_t;

#define NULL ((void *)0)
#define offsetof(type, member) __c_offsetof(type, member)

#endif
