#ifndef ZIRAN_ZX_PICTURE_FILE_H
#define ZIRAN_ZX_PICTURE_FILE_H
#include <stddef.h>

/* An image provider may name a file on this device instead of keeping its bytes, if the
 * reader set EDGE to ZX_PICTURE_FILES: its LOAD then gives a ZxPictureFile as the bytes
 * and ZX_PICTURE_FILE as their type. The window reads the file away from the program
 * when it decodes the picture, and again when it needs it larger. */
#define ZX_PICTURE_FILE "image/x-ziran-file"
#define ZX_PICTURE_FILES -1

typedef struct {
  size_t length; /* of the file, or 0 if nobody said */
  int width, height;
  int rounds; /* a JPEG whose pixels come in more than one, such as a progressive one */
  char mime[32];
  char path[1]; /* longer, with its end; on Android also a content: address */
} ZxPictureFile;

#endif
