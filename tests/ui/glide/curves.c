/* Compare src/ui/glide.c with the curves of Android's own OverScroller.
 *
 * Run: cc -Isrc tests/ui/glide/curves.c src/ui/glide.c -lm -o /tmp/ziran-glide-curves
 *      /tmp/ziran-glide-curves tests/ui/glide/curves.txt */
#include "ui/glide.h"
#include <stdio.h>

int main(int argc, char **argv) {
  FILE *f = argc == 2 ? fopen(argv[1], "r") : NULL;
  if (!f) {
    fputs("pass curves.txt\n", stderr);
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
    while ((end = fgetc(f)) == ' ') {
      if (fscanf(f, "%d", &place) != 1 || !g.running) {
        wrong = 1;
        break;
      }
      ui_glide_move(&g, now += 16);
      step++;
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
  return bad || !cases;
}
