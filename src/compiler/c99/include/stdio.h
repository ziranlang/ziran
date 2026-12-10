/* stdio is a host capability, not portable module code. Portable modules
 * compute and return; hosts observe through exported functions. Use the
 * ziran.h host calls for explicit output. */
#ifndef ZIRAN_STDIO_H
#define ZIRAN_STDIO_H
#error "stdio.h is a host capability: portable C modules use ziran.h host calls"
#endif
