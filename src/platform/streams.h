#ifndef ZIRAN_PLATFORM_STREAMS_H
#define ZIRAN_PLATFORM_STREAMS_H
#include <stddef.h>
#include <stdio.h>

/* Temporary binary streams replace GNU-only memory FILE extensions. */
FILE *host_stream_input(const void *bytes, size_t length);
/* Flush, rewind, read and close; output is malloc-owned and NUL-terminated. */
int host_stream_finish(FILE *stream, char **bytes, size_t *length);
#endif
