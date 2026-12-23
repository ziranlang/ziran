#ifndef ZIRAN_GPU_JPEG_H
#define ZIRAN_GPU_JPEG_H
#include <stddef.h>
#include <stdint.h>

/* The most pixels of a JPEG. Phones take photos of 200 megapixels, which cost no more
 * memory than what is left of them on the display. One that comes in rounds takes 3 to
 * 6 bytes for each. */
enum { JPEG_PIXELS = 1 << 28, JPEG_ROUND_PIXELS = 1 << 26 };

typedef struct {
  int w, h;
  /* Its pixels come in several rounds, as in progressive photos. A decoder then keeps
   * the whole picture in memory, however small it is shown. */
  int rounds;
} JpegHead;

/* What a JPEG says about itself before its pixels. Returns 0 if it says nothing. */
static inline int jpeg_head(const unsigned char *bytes, size_t length, JpegHead *head) {
  *head = (JpegHead){0};
  if (length < 4 || bytes[0] != 0xff || bytes[1] != 0xd8) {
    return 0;
  }
  int parts = 0;
  for (size_t at = 2; length - at >= 4 && bytes[at] == 0xff;) {
    int marker = bytes[at + 1];
    if (marker == 0xff) {
      at++;
      continue;
    }
    size_t size = (size_t)bytes[at + 2] << 8 | bytes[at + 3];
    if (size < 2 || size > length - at - 2) {
      return 0;
    }
    const unsigned char *segment = bytes + at + 4;
    if (marker == 0xda) {
      head->rounds |= size < 3 || segment[0] < parts;
      return head->w > 0 && head->h > 0;
    }
    if (marker >= 0xc0 && marker <= 0xcf && marker != 0xc4 && marker != 0xc8 &&
        marker != 0xcc && size >= 8) {
      head->h = segment[1] << 8 | segment[2];
      head->w = segment[3] << 8 | segment[4];
      parts = segment[5];
      head->rounds = (marker & 3) == 2;
    }
    at += 2 + size;
  }
  return 0;
}

static inline int jpeg_fits(const JpegHead *head) {
  return (int64_t)head->w * head->h <= (head->rounds ? JPEG_ROUND_PIXELS : JPEG_PIXELS);
}

#endif
