/* Compare src/ui/glide.c with the curves of Android's own OverScroller and with how far
 * its EdgeEffect stretches contents.
 *
 * Run: cc -Isrc tests/ui/glide/curves.c src/ui/glide.c -lm -o /tmp/ziran-glide-curves
 *      /tmp/ziran-glide-curves tests/ui/glide/curves.txt tests/ui/glide/stretch.txt */
#include "app.h"
#include "ui/glide.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int stretches(const char *path) {
  FILE *f = fopen(path, "r");
  if (!f) {
    return 1;
  }
  float length, distance, amount, farthest = 0;
  int cases = 0, bad = 0, steps = 0;
  while (fscanf(f, "%f", &length) == 1) {
    Stretch s;
    memset(&s, 0, sizeof s);
    double now = 1000;
    int wrong = 0, end;
    while ((end = fgetc(f)) == ' ') {
      char what;
      float by = 0;
      if (fscanf(f, "%c", &what) != 1 ||
          (what != 'f' && what != 'r' && fscanf(f, "%f", &by) != 1) ||
          fscanf(f, "%f %f", &distance, &amount) != 2) {
        wrong = 1;
        break;
      }
      if (what == 'p') {
        ui_stretch_pull(&s, by);
      } else if (what == 'r') {
        ui_stretch_release(&s, now);
      } else if (what == 'a') {
        ui_stretch_absorb(&s, now, by);
      } else {
        ui_stretch_move(&s, now += 16, length);
      }
      steps++;
      farthest = fmaxf(farthest, fabsf(s.distance - distance));
      if (fabsf(s.distance - distance) > 1e-5f ||
          fabsf(ui_stretch_amount(&s) - amount) > 1e-6f) {
        wrong = 1;
      }
    }
    bad += wrong;
    cases++;
  }
  fclose(f);
  printf("%d of %d stretches as on Android, %d steps, at most %g apart\n", cases - bad,
         cases, steps, farthest);
  return bad || !cases;
}

/* The renderer looks up what a place shows. Android's reverseMapStart and reverseMapEnd
 * tell where something shows; one has to undo the other. */
static int mapping(void) {
  for (float over = 0.002f; over < 0.034f; over += 0.002f) {
    for (float at = 0; at <= 0.95f; at += 0.05f) {
      float start = at * (1 + over) * (1 + over) /
                    (1 + .3f * over + .7f * at * over * over + .7f * at * over);
      float o = -over;
      float end = (.3f * o * o - .3f * at * o * o + 1.3f * at * o - o - at) /
                  (.7f * at * o * o - .7f * at * o - .7f * o * o + o - 1);
      if ((start <= 1 &&
           fabsf(app_stretch_source(over, start * 1000, 1000) - at * 1000) > .01f) ||
          (end >= 0 &&
           fabsf(app_stretch_source(o, end * 1000, 1000) - at * 1000) > .01f)) {
        printf("%g at %g: %g, %g\n", over, at,
               app_stretch_source(over, start * 1000, 1000),
               app_stretch_source(o, end * 1000, 1000));
        return 1;
      }
    }
  }
  puts("The picture is stretched as on Android");
  return 0;
}

int main(int argc, char **argv) {
  FILE *f = argc == 3 ? fopen(argv[1], "r") : NULL;
  if (!f) {
    fputs("pass curves.txt and stretch.txt\n", stderr);
    return 2;
  }
  float density, friction;
  int start, speed, least, most, over, cases = 0, bad = 0;
  while (fscanf(f, "%f %f %d %d %d %d %d", &density, &friction, &start, &speed, &least,
                &most, &over) == 7) {
    Glide g;
    double now = 1000;
    int place, end, step = 0, wrong = 0, last = start;
    ui_glide_start(&g, now, density, friction, start, speed, least, most, over);
    int direction = ui_glide_direction(&g);
    if (start >= least && start <= most && g.end > least && g.end < most &&
        g.end != start && !direction) {
      fprintf(stderr, "curve %d missed a one-way glide\n", cases);
      wrong = 1;
    }
    while ((end = fgetc(f)) == ' ') {
      if (fscanf(f, "%d", &place) != 1 || !g.running) {
        wrong = 1;
        break;
      }
      ui_glide_move(&g, now += 16);
      step++;
      if ((direction > 0 && place < last) || (direction < 0 && place > last)) {
        fprintf(stderr, "curve %d reversed after a one-way prediction\n", cases);
        wrong = 1;
      }
      if (g.place != place && !wrong) {
        printf("%g %g %d %d: %d after %d ms, Android %d\n", density, friction, start,
               speed, g.place, 16 * step, place);
        wrong = 1;
      }
      last = place;
    }
    wrong |= g.running || g.place != last;
    bad += wrong;
    cases++;
  }
  fclose(f);
  printf("%d of %d curves as on Android\n", cases - bad, cases);
  bad += stretches(argv[2]) + mapping();
  return bad || !cases;
}
