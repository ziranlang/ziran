#include "../../../src/ui/css/internal.h"
#include "../../../src/ui/css/motion.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
  if (argc < 3) {
    return 2;
  }
  if (!strcmp(argv[1], "time")) {
    double value;
    if (css_time_read(argv[2], &value)) {
      printf("{\"valid\":true,\"value\":%.17g}\n", value);
    } else {
      puts("{\"valid\":false}");
    }
  } else if (!strcmp(argv[1], "ease")) {
    CssEasing easing;
    if (css_easing_read(argv[2], &easing)) {
      double progress = argc > 3 ? strtod(argv[3], NULL) : .5;
      int before = argc > 4 ? atoi(argv[4]) : 0;
      printf("{\"valid\":true,\"value\":%.17g}\n",
             css_easing_value(&easing, progress, before));
    } else {
      puts("{\"valid\":false}");
    }
  } else if (!strcmp(argv[1], "spec")) {
    const CssMotionSpec *spec = NULL;
    const char *cursor = argv[2];
    CssDeclaration declaration;
    while (css_declaration(&cursor, &declaration)) {
      css_motion_declaration(declaration.name, declaration.value, "probe", &spec);
    }
    CssAnimation animation = {.easing = css_ease};
    if (css_motion_animations(spec)) {
      animation = css_motion_animation(spec, 0);
    }
    unsigned width = 0;
    uint64_t mask = css_motion_properties("width");
    while (width < CSS_MOTION_PROPERTIES && !(mask & (UINT64_C(1) << width))) {
      width++;
    }
    CssTransition transition;
    int active = css_motion_transition(spec, width, &transition);
    printf("{\"animations\":%zu,\"duration\":%.17g,\"delay\":%.17g,"
           "\"iterations\":%.17g,\"direction\":%u,\"fill\":%u,\"paused\":%d,"
           "\"eased\":%.17g,\"transition\":%s,\"transition_duration\":%.17g,"
           "\"transition_delay\":%.17g,\"transition_eased\":%.17g}\n",
           css_motion_animations(spec), animation.timing.duration,
           animation.timing.delay, animation.timing.iterations,
           animation.timing.direction, animation.timing.fill, animation.paused,
           css_easing_value(&animation.easing, .5, 0), active ? "true" : "false",
           active ? transition.duration : 0, active ? transition.delay : 0,
           active ? css_easing_value(&transition.easing, .5, 0) : 0);
  } else {
    return 2;
  }
  css_motion_reset();
  return 0;
}
