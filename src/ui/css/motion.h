#ifndef ZIRAN_CSS_MOTION_H
#define ZIRAN_CSS_MOTION_H

#include "css.h"
#include <stdint.h>

typedef enum {
  CSS_EASE_LINEAR,
  CSS_EASE_BEZIER,
  CSS_EASE_STEPS,
  CSS_EASE_PIECEWISE
} CssEasingKind;

enum { CSS_EASING_POINTS = 64 };

typedef struct {
  double input, output;
} CssEasingPoint;

typedef enum {
  CSS_STEP_END,
  CSS_STEP_START,
  CSS_STEP_NONE,
  CSS_STEP_BOTH
} CssStepPosition;

typedef struct {
  CssEasingKind kind;
  float x1, y1, x2, y2;
  unsigned steps;
  CssStepPosition position;
  unsigned count;
  const CssEasingPoint *points;
} CssEasing;

typedef enum {
  CSS_PLAY_NORMAL,
  CSS_PLAY_REVERSE,
  CSS_PLAY_ALTERNATE,
  CSS_PLAY_ALTERNATE_REVERSE
} CssAnimationDirection;

enum { CSS_FILL_BACKWARDS = 1, CSS_FILL_FORWARDS = 2 };

typedef struct {
  double duration, delay, iterations;
  CssAnimationDirection direction;
  unsigned fill;
} CssAnimationTiming;

extern const CssEasing css_ease;
int css_easing_read(const char *, CssEasing *);
void css_easing_reset(void);
double css_easing_value(const CssEasing *, double progress, int before);
int css_time_read(const char *, double *);
int css_animation_progress(const CssAnimationTiming *, double elapsed, double *progress,
                           int *before, int *running);

typedef struct CssMotionSpec CssMotionSpec;

typedef struct {
  const char *name;
  const char *scope;
  CssAnimationTiming timing;
  CssEasing easing;
  int paused;
} CssAnimation;

typedef struct {
  double duration, delay;
  CssEasing easing;
} CssTransition;

typedef struct {
  double number;
  unsigned char mode, specified;
} CssMotionValue;

enum { CSS_MOTION_PROPERTIES = 31 };

uint64_t css_motion_properties(const char *);
CssMotionValue css_motion_get(const Style *, unsigned);
void css_motion_set(Style *, unsigned, CssMotionValue);
int css_motion_equal(CssMotionValue, CssMotionValue);
int css_motion_interpolable(unsigned, CssMotionValue, CssMotionValue);
CssMotionValue css_motion_interpolate(unsigned, CssMotionValue, CssMotionValue,
                                      double progress);
int css_motion_declaration(const char *, const char *, const char *,
                           const CssMotionSpec **);
int css_has_transition_rules(void);
void css_motion_reset(void);
int css_motion_transition(const CssMotionSpec *, unsigned, CssTransition *);
size_t css_motion_animations(const CssMotionSpec *);
CssAnimation css_motion_animation(const CssMotionSpec *, size_t);
int css_motion_keyframe_easing(const CssMotionSpec *, CssEasing *);
uint64_t css_keyframe_declarations(const char *, Style *, const Style *, const char *);

typedef struct {
  double position;
  uint64_t properties;
  CssEasing easing;
  int custom_easing;
  Style style;
} CssKeyframe;

typedef struct CssAnimationFrames {
  const struct CssAnimationFrames *next;
  size_t index, count;
  const void *definition;
  CssKeyframe frames[];
} CssAnimationFrames;

#endif
