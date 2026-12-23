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
