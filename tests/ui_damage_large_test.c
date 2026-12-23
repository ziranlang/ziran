/* Run from the checkout root:
 * cc -std=c11 -O1 -g -fsanitize=address,undefined \
 *   tests/ui_damage_large_test.c src/ui/damage.c -lm -o /var/tmp/ui-damage-large
 * /var/tmp/ui-damage-large
 * Only rectangle/group paints are used; unexpected provider calls abort.
 */
#include "../src/ui/damage.h"
#include "../src/ui/scene3d.h"
#include "../src/ui/text_layout.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int text_font_width(TextFont font, const char *text) {
  (void)font;
  (void)text;
  abort();
}

int platform_text_height(int font, float size, int weight, int italic) {
  (void)font;
  (void)size;
  (void)weight;
  (void)italic;
  abort();
}

uint64_t scene3d_frame_hash(const Scene3d *scene) {
  (void)scene;
  abort();
}

static void bounds(AppClip actual, AppClip expected) {
  if (memcmp(&actual, &expected, sizeof actual)) {
    fprintf(stderr, "bounds actual %d,%d %dx%d expected %d,%d %dx%d\n", actual.x,
            actual.y, actual.w, actual.h, expected.x, expected.y, expected.w,
            expected.h);
    abort();
  }
}

int main(void) {
  App *app = calloc(1, sizeof *app);
  assert(app);
  app->w = app->h = 1000;
  app->nrect = app->npaint = 40000;
  for (int i = 0; i < app->nrect; i++) {
    app->rect[i] = (AppRect){.x = 1, .y = 1, .w = 1, .h = 1, .color = 0x123456};
    app->paint[i] = (AppPaint){.kind = PaintRect, .index = i};
  }
  app->rect[35000] = (AppRect){.x = 40, .y = 60, .w = 4, .h = 5, .color = 0x123456};
  UiDamage damage = {0};
  AppClip clip;
  assert(ui_damage_update(&damage, app, &clip));
  bounds(clip, (AppClip){0, 0, 1000, 1000});
  assert(!ui_damage_update(&damage, app, &clip));
  /* Remove the first command and move a high-index item. The preserved
   * suffix stops after that item, exercising signed one-based lookup >32767. */
  memmove(app->paint, app->paint + 1, (size_t)(--app->npaint) * sizeof *app->paint);
  app->rect[35000].color++;
  app->rect[35000].x = app->rect[35000].y = 5;
  assert(ui_damage_update(&damage, app, &clip));
  bounds(clip, (AppClip){1, 1, 43, 64});
  assert(!ui_damage_update(&damage, app, &clip));
  ui_damage_dispose(&damage);
  assert(!damage.positions && !damage.paints && !damage.pending && !damage.spaces);

  /* Both opening markers occur above signed-16-bit paint positions. */
  app->npaint = 33005;
  for (int i = 0; i < 33000; i++) {
    app->paint[i] = (AppPaint){.kind = PaintRect, .index = i, .clipped = 1};
  }
  app->rect[35000] = (AppRect){.x = 10, .y = 12, .w = 3, .h = 4, .color = 1};
  app->paint[33000] = (AppPaint){.kind = PaintOpacityBegin, .index = 128};
  app->paint[33001] = (AppPaint){
      .kind = PaintTransformBegin, .index = 1, .transform = {1, 0, 0, 1, 7, 9}};
  app->paint[33002] = (AppPaint){.kind = PaintRect, .index = 35000};
  app->paint[33003] = (AppPaint){.kind = PaintTransformEnd};
  app->paint[33004] = (AppPaint){.kind = PaintOpacityEnd};
  assert(ui_damage_update(&damage, app, &clip));
  bounds(damage.paints[33000].box, (AppClip){16, 20, 5, 6});
  bounds(damage.paints[33001].box, (AppClip){16, 20, 5, 6});
  bounds(damage.paints[33003].box, (AppClip){16, 20, 5, 6});
  bounds(damage.paints[33004].box, (AppClip){16, 20, 5, 6});
  assert(!ui_damage_update(&damage, app, &clip));
  app->rect[35000].color++;
  assert(ui_damage_update(&damage, app, &clip));
  bounds(clip, (AppClip){16, 20, 5, 6});
  ui_damage_dispose(&damage);
  free(app);
  puts("damage: >32767 paint lookup and transform/opacity groups passed");
  return 0;
}
