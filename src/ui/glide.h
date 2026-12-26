#ifndef ZIRAN_UI_GLIDE_H
#define ZIRAN_UI_GLIDE_H
/* The motion of contents that a finger let go of, as in Android's OverScroller: they
 * glide on, may run into an end and spring back. Places are in pixels of the display,
 * speeds in pixels a second and times in milliseconds. */
#define GLIDE_FRICTION 0.015

typedef struct {
  int place, end, running;
  float speed;
  int state, start, first_speed, over;
  int duration, whole_duration, whole_distance;
  float friction, pull, slowing;
  double since;
} Glide;

/* DENSITY is the number of display pixels in one pixel of the layout. */
void ui_glide_start(Glide *, double time, float density, float friction, int place,
                    int speed, int least, int most, int over);
/* From one place to another in a fixed time, slow at both ends: a view that turns its
 * page. */
void ui_glide_turn(Glide *, double time, int place, int end, int duration);
/* Direction of the remaining motion, or zero if still or able to reverse. */
int ui_glide_direction(const Glide *);
/* Moves on to TIME. Returns whether it still runs. */
int ui_glide_move(Glide *, double time);
/* Where a glide with these values would end. */
int ui_glide_end(float density, float friction, int place, int speed, int least,
                 int most, int over);

/* The light at an end that a finger pulls beyond or a glide runs into, as EdgeEffect
 * draws it before Android 12: part of a large circle that reaches into the contents. */
typedef struct {
  int state;
  float strength, reach;   /* Shown now, from 0 to 1. */
  float along, along_goal; /* Where the finger is along the end, from 0 to 1. */
  float pulled, depth;     /* DEPTH is the most that it reaches, in display pixels. */
  float strength_from, strength_to, reach_from, reach_to, duration;
  double since;
} Glow;

/* DISTANCE is part of the length of the contents' box. */
void ui_glow_pull(Glow *, double time, float distance, float along);
void ui_glow_release(Glow *, double time);
/* A glide of SPEED display pixels a second runs into the end. */
void ui_glow_absorb(Glow *, double time, float speed);
/* Moves on to TIME. Returns whether it still shows. */
int ui_glow_move(Glow *, double time);

/* How far contents are stretched at an end, as EdgeEffect does it since Android 12: by
 * part of the length of their box, from 0 to 1. A spring takes it back. */
typedef struct {
  int state;
  float distance, pulled, speed;
  double since;
} Stretch;

/* Pulls on by DISTANCE, or lets go again if it is negative. Returns what it took. */
float ui_stretch_pull(Stretch *, float distance);
void ui_stretch_release(Stretch *, double time);
/* A glide runs into the end with SPEED display pixels a second. */
void ui_stretch_absorb(Stretch *, double time, float speed);
/* Moves on to TIME, for a box of SIZE display pixels. Returns whether it goes on. */
int ui_stretch_move(Stretch *, double time, float size);
/* How much longer the contents get, from 0 to 1. */
float ui_stretch_amount(const Stretch *);
#endif
