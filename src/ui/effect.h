#ifndef ZIRAN_UI_EFFECT_H
#define ZIRAN_UI_EFFECT_H

/* What happens to the finished picture of an element before it joins what is below:
 * one function of `filter`, or its `mix-blend-mode`. Values that styles name are never
 * freed or changed, so every thread may keep a pointer to one. */
enum { EFFECT_COLORS = 1, EFFECT_BLUR, EFFECT_SHADOW, EFFECT_BLEND };

/* The modes of EFFECT_BLEND in the order of the shader in platform/gpu/effect.h. */
enum {
  BLEND_MULTIPLY = 1,
  BLEND_SCREEN,
  BLEND_OVERLAY,
  BLEND_DARKEN,
  BLEND_LIGHTEN,
  BLEND_COLOR_DODGE,
  BLEND_COLOR_BURN,
  BLEND_HARD_LIGHT,
  BLEND_SOFT_LIGHT,
  BLEND_DIFFERENCE,
  BLEND_EXCLUSION,
  BLEND_HUE,
  BLEND_SATURATION,
  BLEND_COLOR,
  BLEND_LUMINOSITY,
  BLEND_PLUS_LIGHTER
};

/* COLORS: four rows of five numbers that make red, green, blue and alpha out of those
 * and one. BLUR: the standard deviation. SHADOW: the way right and down, the standard
 * deviation and red, green, blue and alpha. BLEND: the mode. */
typedef struct AppEffect {
  int kind;
  float value[20];
} AppEffect;

enum { EFFECT_STEPS = 8 };

/* The functions of a filter in their order. */
typedef struct AppFilter {
  int count;
  AppEffect step[EFFECT_STEPS];
} AppFilter;

/* How far beyond what it changes an effect paints, without a shadow's way. */
static inline float effect_reach(const AppEffect *effect) {
  return effect->kind == EFFECT_BLUR     ? 3 * effect->value[0]
         : effect->kind == EFFECT_SHADOW ? 3 * effect->value[2]
                                         : 0;
}
#endif
