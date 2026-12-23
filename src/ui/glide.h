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
/* Moves on to TIME. Returns whether it still runs. */
int ui_glide_move(Glide *, double time);
/* Where a glide with these values would end. */
int ui_glide_end(float density, float friction, int place, int speed, int least,
                 int most, int over);
#endif
