#ifndef ZIRAN_UI_GAUGE_H
#define ZIRAN_UI_GAUGE_H

#include "../bundle_internal.h"

typedef enum { GAUGE_NONE, GAUGE_PROGRESS, GAUGE_METER } GaugeKind;

typedef enum { GAUGE_OPTIMUM, GAUGE_SUBOPTIMAL, GAUGE_POOR } GaugeRegion;

typedef struct {
  double min, max, value, low, high, optimum, position;
  GaugeRegion region;
} GaugeModel;

GaugeKind ui_gauge_kind(const Node *);
GaugeModel ui_gauge_model(const Node *, GaugeKind);

#endif
