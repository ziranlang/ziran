#include "glide.h"
#include <math.h>
#include <stdlib.h>

enum { GLIDING, SPRINGING, BOUNCING, TURNING };

#define SAMPLES 100
#define BEND 0.35f
#define GRAVITY 2000.0f

static float places[SAMPLES + 1], times[SAMPLES + 1];

static float slowing_rate(void) {
  return (float)(log(0.78) / log(0.9));
}

/* The place along a curve from 0 to 1 for a part of its time, and the reverse. */
static void sample(void) {
  float low_time = 0, low_place = 0;
  for (int i = 0; i < SAMPLES; i++) {
    float part = (float)i / SAMPLES, high = 1, x, bend, found;
    for (;;) {
      x = low_time + (high - low_time) / 2;
      bend = 3 * x * (1 - x);
      found = bend * ((1 - x) * (0.5f * BEND) + x * (1 - (1 - BEND))) + x * x * x;
      if (fabs(found - part) < 1E-5) {
        break;
      }
      if (found > part) {
        high = x;
      } else {
        low_time = x;
      }
    }
    places[i] = bend * ((1 - x) * 0.5f + x) + x * x * x;
    high = 1;
    for (;;) {
      x = low_place + (high - low_place) / 2;
      bend = 3 * x * (1 - x);
      found = bend * ((1 - x) * 0.5f + x) + x * x * x;
      if (fabs(found - part) < 1E-5) {
        break;
      }
      if (found > part) {
        high = x;
      } else {
        low_place = x;
      }
    }
    times[i] = bend * ((1 - x) * (0.5f * BEND) + x * (1 - (1 - BEND))) + x * x * x;
  }
  places[SAMPLES] = times[SAMPLES] = 1;
}

static double level(const Glide *g, int speed) {
  return log(BEND * abs(speed) / (g->friction * g->pull));
}

static double whole_distance(const Glide *g, int speed) {
  double rate = slowing_rate();
  return g->friction * g->pull * exp(rate / (rate - 1) * level(g, speed));
}

static float against(int speed) {
  return speed > 0 ? -GRAVITY : GRAVITY;
}

static int sign(double value) {
  return (value > 0) - (value < 0);
}

static void spring_back(Glide *g, int start, int end) {
  int delta = start - end;
  g->running = 1;
  g->state = SPRINGING;
  g->place = g->start = start;
  g->end = end;
  g->slowing = against(delta);
  g->first_speed = -delta;
  g->over = abs(delta);
  g->duration = (int)(1000 * sqrt(-2.0 * delta / g->slowing));
}

static void reach_end(Glide *g) {
  float square = (float)g->first_speed * g->first_speed;
  float distance = square / (2 * fabsf(g->slowing));
  if (distance > g->over) {
    g->slowing = -sign(g->first_speed) * square / (2.0f * g->over);
    distance = (float)g->over;
  }
  g->over = (int)distance;
  g->state = BOUNCING;
  g->end = g->start + (int)(g->first_speed > 0 ? distance : -distance);
  g->duration = -(int)(1000.0f * g->first_speed / g->slowing);
}

static void glide(Glide *g, int start, int speed, int least, int most);

static void start_outside(Glide *g, int start, int least, int most, int speed) {
  int above = start > most, edge = above ? most : least, over = start - edge;
  if ((double)over * speed >= 0) {
    g->slowing = against(speed ? speed : over);
    float apex = -speed / g->slowing, square = (float)speed * speed;
    float total = (float)sqrt(2.0 * (square / 2 / fabsf(g->slowing) + abs(over)) /
                              fabsf(g->slowing));
    g->since -= (int)(1000 * (total - apex));
    g->place = g->start = edge;
    g->first_speed = (int)(-g->slowing * total);
    reach_end(g);
  } else if (whole_distance(g, speed) > abs(over)) {
    glide(g, start, speed, above ? least : start, above ? start : most);
  } else {
    spring_back(g, start, edge);
  }
}

static void stop_at(Glide *g, int end) {
  float part = fabsf((float)(end - g->start) / (g->end - g->start));
  int index = (int)(SAMPLES * part);
  if (index < SAMPLES) {
    float low = (float)index / SAMPLES, high = (float)(index + 1) / SAMPLES;
    g->duration =
        (int)(g->duration * (times[index] + (part - low) / (high - low) *
                                                (times[index + 1] - times[index])));
  }
  g->end = end;
}

static void glide(Glide *g, int start, int speed, int least, int most) {
  g->running = 1;
  g->speed = (float)speed;
  g->first_speed = speed;
  g->duration = g->whole_duration = 0;
  g->place = g->start = start;
  if (start > most || start < least) {
    start_outside(g, start, least, most, speed);
    return;
  }
  g->state = GLIDING;
  double distance = 0;
  if (speed) {
    g->duration = g->whole_duration =
        (int)(1000 * exp(level(g, speed) / (slowing_rate() - 1.0)));
    distance = whole_distance(g, speed);
  }
  g->whole_distance = (int)(distance * sign(speed));
  g->end = start + g->whole_distance;
  if (g->end < least) {
    stop_at(g, least);
  }
  if (g->end > most) {
    stop_at(g, most);
  }
}

void ui_glide_start(Glide *g, double time, float density, float friction, int place,
                    int speed, int least, int most, int over) {
  if (!times[SAMPLES]) {
    sample();
  }
  *g = (Glide){.since = floor(time), .friction = friction, .over = over};
  /* Gravity in inches of 160 layout pixels, and a factor that Android's authors tuned
   * by hand. */
  g->pull = 9.80665f * 39.37f * (density * 160) * 0.84f;
  glide(g, place, speed, least, most);
}

void ui_glide_turn(Glide *g, double time, int place, int end, int duration) {
  *g = (Glide){.since = floor(time), .state = TURNING, .running = 1};
  g->place = g->start = place;
  g->end = end;
  g->duration = duration;
}

static int move(Glide *g, double time) {
  long at = (long)(floor(time) - g->since);
  if (!at) {
    return g->duration > 0;
  }
  if (at > g->duration) {
    return 0;
  }
  double distance;
  if (g->state == GLIDING) {
    float part = (float)at / g->whole_duration, place = 1, speed = 0;
    int index = (int)(SAMPLES * part);
    if (index < SAMPLES) {
      float low = (float)index / SAMPLES, high = (float)(index + 1) / SAMPLES;
      speed = (places[index + 1] - places[index]) / (high - low);
      place = places[index] + (part - low) * speed;
    }
    distance = place * g->whole_distance;
    g->speed = speed * g->whole_distance / g->whole_duration * 1000;
  } else if (g->state == BOUNCING) {
    float t = at / 1000.0f;
    g->speed = g->first_speed + g->slowing * t;
    distance = g->first_speed * t + g->slowing * t * t / 2;
  } else if (g->state == TURNING) {
    double part = cos(((double)at / g->duration + 1) * acos(-1)) / 2 + 0.5;
    g->place = g->start + (int)(part * (g->end - g->start));
    return at < g->duration;
  } else {
    float t = (float)at / g->duration, square = t * t;
    int way = sign(g->first_speed);
    distance = way * g->over * (3 * square - 2 * t * square);
    g->speed = way * g->over * 6.0f * (-t + square);
  }
  g->place = g->start + (int)floor(distance + 0.5);
  return 1;
}

int ui_glide_move(Glide *g, double time) {
  while (g->running && !move(g, time)) {
    if (g->state == GLIDING && g->duration < g->whole_duration) {
      g->place = g->start = g->end;
      g->first_speed = (int)g->speed;
      g->slowing = against(g->first_speed);
      g->since += g->duration;
      reach_end(g);
    } else if (g->state == BOUNCING) {
      g->since += g->duration;
      spring_back(g, g->end, g->start);
    } else {
      g->place = g->end;
      g->running = 0;
    }
    if (g->running) {
      move(g, time);
      break;
    }
  }
  return g->running;
}

int ui_glide_end(float density, float friction, int place, int speed, int least,
                 int most, int over) {
  Glide g;
  ui_glide_start(&g, 0, density, friction, place, speed, least, most, over);
  return g.end;
}

enum { DARK, PULLED, ABSORBING, FADING, WEAKENING };

#define STRONGEST 0.15f

static void glow_to(Glow *g, int state, double time, float duration, float strength,
                    float reach) {
  g->state = state;
  g->since = time;
  g->duration = duration;
  g->strength_from = g->strength;
  g->reach_from = g->reach;
  g->strength_to = strength;
  g->reach_to = reach;
}

void ui_glow_pull(Glow *g, double time, float distance, float along) {
  g->along_goal = along;
  if (g->state == WEAKENING && time - g->since < g->duration) {
    return;
  }
  g->pulled += distance;
  if (g->pulled == 0) {
    g->strength = g->reach = 0;
  } else {
    g->strength = fminf(STRONGEST, g->strength + fabsf(distance) * 0.8f);
    double room = sqrt(fabsf(g->pulled) * g->depth);
    g->reach = room > 0 ? (float)(fmax(0, 1 - 1 / room - 0.3) / 0.7) : 0;
  }
  glow_to(g, PULLED, time, 167, g->strength, g->reach);
}

void ui_glow_release(Glow *g, double time) {
  g->pulled = 0;
  if (g->state == PULLED || g->state == WEAKENING) {
    glow_to(g, FADING, time, 600, 0, 0);
  }
}

void ui_glow_absorb(Glow *g, double time, float speed) {
  int v = (int)fminf(fmaxf(100, fabsf(speed)), 10000);
  g->strength = 0.09f;
  glow_to(g, ABSORBING, time, 0.15f + v * 0.02f,
          fmaxf(0.09f, fminf(v * 6 * .00001f, STRONGEST)),
          fminf(0.025f + (v * (v / 100) * 0.00015f) / 2, 1));
  g->along_goal = 0.5f;
}

int ui_glow_move(Glow *g, double time) {
  if (g->state == DARK) {
    return 0;
  }
  float part = fminf((float)(time - g->since) / g->duration, 1);
  part = part < 0 ? 0 : part;
  float eased = 1 - (1 - part) * (1 - part);
  g->strength = g->strength_from + (g->strength_to - g->strength_from) * eased;
  g->reach = g->reach_from + (g->reach_to - g->reach_from) * eased;
  g->along = (g->along + g->along_goal) / 2;
  if (part >= 0.999f) {
    if (g->state == PULLED) {
      glow_to(g, WEAKENING, time, 2000, 0, 0);
    } else if (g->state == ABSORBING) {
      glow_to(g, FADING, time, 600, 0, 0);
    } else {
      g->state = g->state == WEAKENING ? FADING : DARK;
    }
  }
  return g->state != DARK;
}

enum { SLACK, HELD, RECEDING };

/* The spring: its frequency and damping, and from where on it moves evenly. */
#define SPRING 24.657
#define DAMPING 0.98
#define EVEN_SPEED 200.0f
#define EVEN_DISTANCE 8.0

static int side(float value) {
  return (value > 0) - (value < 0);
}

float ui_stretch_pull(Stretch *s, float distance) {
  float wanted = fmaxf(0, distance + s->distance), taken = wanted - s->distance;
  if (taken == 0 && s->distance == 0) {
    return 0;
  }
  if (s->state != HELD) {
    s->pulled = s->distance;
  }
  s->pulled = fminf(1, s->pulled + taken);
  s->distance = fmaxf(0, s->pulled);
  s->speed = 0;
  s->state = s->distance == 0 ? SLACK : HELD;
  return taken;
}

void ui_stretch_release(Stretch *s, double time) {
  s->pulled = 0;
  if (s->state == HELD) {
    s->state = RECEDING;
    s->speed = 0;
    s->since = floor(time);
  }
}

void ui_stretch_absorb(Stretch *s, double time, float speed) {
  s->state = RECEDING;
  s->speed = speed * 13;
  s->since = floor(time);
}

static void spring(Stretch *s, double time, float size) {
  float passed = (float)(floor(time) - s->since) / 1000;
  if (passed < 0.001f) {
    return;
  }
  s->since = floor(time);
  double from = s->distance * size;
  if (fabsf(s->speed) <= EVEN_SPEED && fabs(from) < EVEN_DISTANCE &&
      side(s->speed) == -side(s->distance)) {
    s->speed = side(s->speed) * EVEN_SPEED;
    float to = s->distance + s->speed * passed / size;
    int arrived = side(to) != side(s->distance);
    s->distance = arrived ? 0 : to;
    s->speed = arrived ? 0 : s->speed;
    return;
  }
  double wave = SPRING * sqrt(1 - DAMPING * DAMPING), at = wave * passed;
  double swing = (1 / wave) * (DAMPING * SPRING * from + s->speed);
  double left = pow(exp(1), -DAMPING * SPRING * passed);
  double to = left * (from * cos(at) + swing * sin(at));
  double speed =
      to * -SPRING * DAMPING + left * (-wave * from * sin(at) + wave * swing * cos(at));
  s->distance = (float)to / size;
  s->speed = (float)speed;
  if (s->distance > 1) {
    s->distance = 1;
    s->speed = 0;
  }
  double rest = s->distance * size;
  if (rest < 0 || (fabsf(s->speed) < 0.01 && rest < 0.001)) {
    s->distance = s->speed = 0;
  }
}

int ui_stretch_move(Stretch *s, double time, float size) {
  if (s->state == RECEDING) {
    spring(s, time, size);
    if (s->distance == 0 && s->speed == 0) {
      s->state = SLACK;
    }
  }
  return s->state != SLACK;
}

float ui_stretch_amount(const Stretch *s) {
  float part = fminf(s->distance, 1);
  return (float)(0.016f * part + 0.016f * (1 - exp(-part * (exp(1) / 0.33f))));
}
