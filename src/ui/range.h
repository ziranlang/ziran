#ifndef ZIRAN_RANGE_H
#define ZIRAN_RANGE_H
#include "../bundle_internal.h"

typedef struct RangeModel {
  long double min, max, step, base;
  double value;
  int any;
} RangeModel;

typedef struct {
  char *id;
  double value;
  int seen;
} RangeValue;

typedef struct {
  RangeValue *values;
  size_t count;
  double start;
  int changed;
  int waits; /* a touch that may still become a scroll moves nothing */
} RangeState;

int range_kind(const Node *);
RangeModel range_model(const char *min, const char *max, const char *step,
                       const char *initial, const char *value);
double range_clamp(const RangeModel *, double value);
void range_begin(RangeState *);
void range_end(RangeState *);
void range_prepare(RangeState *, Node *, const char *initial, int controlled);
void range_store(RangeState *, const Node *, double value);
double range_pointer(const Node *, int x);
int range_key(const Node *, unsigned long key, double *value);
void range_paint(Bundle *, Node *, int x, int y, int w, int h, unsigned long color);
void range_dispose(RangeState *);
#endif
