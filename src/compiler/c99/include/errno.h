#ifndef ZIRAN_ERRNO_H
#define ZIRAN_ERRNO_H
#define EDOM 33
#define ERANGE 34
#define EILSEQ 84
/* Each image links tentative definitions into one shared object. */
int __ziran_errno;
#define errno __ziran_errno
#endif
