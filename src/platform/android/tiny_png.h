#ifndef ZIRAN_ANDROID_TINY_PNG_H
#define ZIRAN_ANDROID_TINY_PNG_H
#include <stddef.h>

/* Previews of a few hundred bytes, which a list brings by the dozen. Java needs a
 * millisecond for each. */
enum { TINY_PNG_BYTES = 1 << 12, TINY_PNG_PIXELS = 1 << 10 };

/* Writes the pixels of a PNG as premultiplied RGBA, without gaps between the rows.
 * Returns 0 for a picture that is larger, damaged or of a rarer kind. */
int tiny_png(const unsigned char *png, size_t length,
             unsigned char rgba[TINY_PNG_PIXELS * 4], int *width, int *height);
#endif
