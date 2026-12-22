/* A stand-in for ClearType under Wine, whose DirectWrite gives a pixel's three
 * stripes the same coverage. It draws Wine's own glyphs three times as wide and
 * spreads each sample over five stripes, as LCD filters do, so the fixture sees
 * coverage of the kind Windows produces. It replaces two calls of Wine's shared
 * DirectWrite factory; the code under test stays the same. Real Windows runs
 * the fixture without it. */
#ifndef ZIRAN_TEST_TEXT_STRIPES_H
#define ZIRAN_TEST_TEXT_STRIPES_H
#include <dwrite_2.h>

typedef struct {
  float gamma, contrast, gray_contrast, level;
  int smoothing; /* 0 off, 1 gray, 2 ClearType */
  DWRITE_PIXEL_GEOMETRY geometry;
} StripeSettings;

int stripes_install(void);
void stripes_set(const StripeSettings *);
/* Switches font smoothing for this Windows session, without saving it: 0 off,
 * 1 gray, 2 ClearType. Returns what was set before. */
int smoothing_set(int smoothing);
int running_on_wine(void);
#endif
