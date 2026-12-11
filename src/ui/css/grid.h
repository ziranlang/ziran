#ifndef ZIRAN_CSS_GRID_H
#define ZIRAN_CSS_GRID_H
#include "numeric.h"

enum { CSS_GRID_TRACKS = 64, CSS_GRID_SPAN = 128 };

typedef struct {
  short column[2], row[2];
  unsigned x, y, width, height;
} CssGridItem;

int css_grid_line(const char *, short *);
int css_grid_place(CssGridItem *, unsigned, unsigned *, unsigned *, unsigned);

typedef enum {
  CSS_GRID_PX,
  CSS_GRID_PERCENT,
  CSS_GRID_FR,
  CSS_GRID_AUTO,
  CSS_GRID_MIN_CONTENT,
  CSS_GRID_MAX_CONTENT
} CssGridUnit;

typedef struct {
  double value;
  CssGridUnit unit;
} CssGridBreadth;

typedef struct {
  CssGridBreadth min, max;
  unsigned char fit;
} CssGridTrack;

typedef struct CssGridTracks {
  struct CssGridTracks *next;
  unsigned count;
  CssGridTrack tracks[CSS_GRID_TRACKS];
  CssNumericContext context;
  char text[512];
} CssGridTracks;

/* The parser leaves output unchanged when the bounded grammar is invalid. */
int css_grid_read(const char *, const CssNumericContext *, CssGridTracks *);
const CssGridTracks *css_grid_intern(const char *, const CssNumericContext *);
void css_grid_reset(void);
/* A negative available size means the axis has indefinite space. */
int css_grid_resolve(const CssGridTracks *, double, double, const double *,
                     const double *, double *, unsigned);
#endif
