#pragma once
#include "engine.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

// Give each case its own ID scope. Repeat the original after the variation
// so stale pixels and transient state cannot make an ignored field pass.
enum { W = 820, H = 360 };

typedef unsigned char Raster[H][W][4];
static Raster surface, reference;

static CuiEngine engine;

static void begin(int scope) {
  zx_cui_engine_begin(&engine, W, H, .016f, false);
  cui_push_id_int(engine.ui, scope);
}

static void finish(void) {
  cui_pop_id(engine.ui);
  zx_cui_engine_end(&engine);
  zx_cui_engine_render(&engine, surface, W, H, W * 4);
}

static void check(int pass, const char *name) {
  if (!pass) {
    memcpy(reference, surface, sizeof surface);
    return;
  }
  int changes = 0;
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      changes += memcmp(surface[y][x], reference[y][x], 4) != 0;
    }
  }
  if (pass == 1 ? changes < 10 : changes != 0) {
    fprintf(stderr, "%s pass %d: %d changed pixels\n", name, pass, changes);
    assert(false);
  }
  if (pass == 2) {
    printf("panel-change %s\n", name);
  }
}

#define SHOW(member, ...) COMPARE(member, 0, __VA_ARGS__)
#define COMPARE(member, click_y, ...) AT(member, 120, click_y, __VA_ARGS__)
#define AT(member, x, y, ...) FRAMES(member, x, y, ((y) ? 3 : 2), __VA_ARGS__)
#define HOVER(member, x, y, ...)                                                       \
  FRAMES(member, 0, 0, 55, cui_input_mouse_move(ui, x, y); __VA_ARGS__)
#define FRAMES(member, click_x, click_y, frames, ...)                                  \
  do {                                                                                 \
    for (int pass = 0; pass < 3; pass++) {                                             \
      bool alt = pass == 1;                                                            \
      for (int frame = 0; frame < frames; frame++) {                                   \
        if (click_y) {                                                                 \
          cui_input_mouse_move(ui, click_x, click_y);                                  \
          if (frame)                                                                   \
            cui_input_mouse_button(ui, CUI_MOUSE_LEFT, frame == 1);                    \
        }                                                                              \
        begin(4 * __LINE__ + pass);                                                    \
        __VA_ARGS__;                                                                   \
        finish();                                                                      \
      }                                                                                \
      check(pass, #member);                                                            \
    }                                                                                  \
  } while (0)
