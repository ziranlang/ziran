#include "engine.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#define EXPORT EMSCRIPTEN_KEEPALIVE
#else
#define EXPORT
#endif

static CuiEngine engine;
static unsigned char pixels[480][640][4];
static cui_date_range range;
static int hour, minute, mode, changes;

EXPORT void fixture_start(int which) {
  if (engine.ui) {
    zx_cui_engine_close(&engine);
  }
  engine = (CuiEngine){0};
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  cui_set_click_on_press(engine.ui, false);
  range = (cui_date_range){{2024, 2, 1}, {2024, 2, 2}};
  if (which == 4) {
    range = (cui_date_range){0};
  }
  if (which == 5) {
    range = (cui_date_range){{2023, 12, 1}, {2023, 12, 2}};
  }
  mode = which;
  changes = 0;
  hour = which == 2 ? 23 : 0;
  minute = which == 2 ? 59 : 0;
}

EXPORT unsigned char *fixture_frame(int action, int x, int y) {
  cui_ctx *ui = engine.ui;
  if (action == 1 || action == 2) {
    CuiPointerEvent p = {.action = action == 1 ? CUI_POINTER_DOWN : CUI_POINTER_UP,
                         .has_position = true,
                         .x = x,
                         .y = y};
    zx_cui_engine_pointer(&engine, &p);
  } else if (action == 3 || action == 4) {
    const cui_key keys[] = {CUI_KEY_TAB,  CUI_KEY_ENTER, CUI_KEY_ESCAPE, CUI_KEY_UP,
                            CUI_KEY_DOWN, CUI_KEY_HOME,  CUI_KEY_END,    CUI_KEY_SPACE};
    cui_input_key(ui, keys[x], action == 3, 0);
  }
  zx_cui_engine_begin(&engine, 640, 480, .016f, false);
  bool changed;
  if (mode == 5) {
    changed = cui_range_calendar(ui, "single", &range, 1);
  } else if (mode == 0) {
    changed = cui_range_calendar(ui, "calendar", &range, 2);
  } else if (mode == 1 || mode == 4) {
    changed = cui_date_range_picker(ui, "range", &range, .label = "Stay",
                                    .placeholder = "Choose dates", .width = CUI_PX(300),
                                    .no_presets = mode == 1);
  } else {
    changed = cui_time_picker(ui, "time", &hour, &minute, .label = "When",
                              .width = CUI_PX(200), .twelve_hour = mode == 3,
                              .minute_step = mode == 3 ? 15 : 7);
  }
  changes += changed;
  zx_cui_engine_end(&engine);
  zx_cui_engine_render(&engine, pixels, 640, 480, 2560);
  return &pixels[0][0][0];
}

static int stamp(cui_date date) {
  return date.year * 10000 + date.month * 100 + date.day;
}

EXPORT int fixture_value(int i) {
  switch (i) {
  case 0:
    return stamp(range.start);
  case 1:
    return stamp(range.end);
  case 2:
    return hour * 100 + minute;
  case 3:
    return changes;
  default:
    return stamp(cui_date_today());
  }
}

#ifndef __EMSCRIPTEN__
static void idle(void) {
  fixture_frame(0, 0, 0);
}

static void click(int x, int y) {
  fixture_frame(1, x, y);
  fixture_frame(2, x, y);
  idle();
}

static void key(int code) {
  fixture_frame(3, code, 0);
  fixture_frame(4, code, 0);
}

static void check(int start, int end, int time, int count) {
  if (fixture_value(0) != start || fixture_value(1) != end ||
      fixture_value(2) != time || changes != count) {
    fprintf(stderr,
            "fixture %d got %d %d %d changes %d, expected %d %d %d changes %d\n", mode,
            fixture_value(0), fixture_value(1), fixture_value(2), changes, start, end,
            time, count);
    assert(false);
  }
}

/* Compare the field to the same literal rendered independently, including
   its label and the empty selection. IDs do not contribute visible text. */
static void reference_field(int which, const char *label, const char *value, int width,
                            const char *icon) {
  fixture_start(which);
  idle();
  static unsigned char field[64][640][4];
  memcpy(field, pixels, sizeof field);
  cui_ctx *ui = engine.ui;
  zx_cui_engine_begin(&engine, 640, 480, .016f, false);
  cui_label(ui, label);
  cui_button(ui, value, .width = CUI_PX(width), .icon = icon);
  zx_cui_engine_end(&engine);
  zx_cui_engine_render(&engine, pixels, 640, 480, 2560);
  assert(!memcmp(field, pixels, sizeof field));
}

void pickers(void) {
  reference_field(4, "Stay", "Choose dates", 300, CUI_ICON_CALENDAR);
  reference_field(1, "Stay", "2024-02-01 – 2024-02-02", 300, CUI_ICON_CALENDAR);
  reference_field(2, "When", "23:59", 200, CUI_ICON_CLOCK);
  reference_field(3, "When", "12:00 AM", 200, CUI_ICON_CLOCK);
  puts("fields cui_time_opts cui_date_range_opts.label cui_date_range_opts.width "
       "cui_date_range_opts.placeholder cui_time_opts.label cui_time_opts.width");
  fixture_start(5);
  idle();
  /* Sunday Dec 31 and Monday Jan 1, with one visible month. */
  click(260, 213);
  check(20231231, 0, 0, 1);
  click(265, 15);
  click(20, 93);
  check(20231231, 20240101, 0, 2);
  click(15, 15);
  click(260, 213);
  check(20231231, 0, 0, 3);
  fixture_start(0);
  idle();
  /* Thursday in the fifth week of February, Friday in the first week of March. */
  click(140, 213);
  check(20240229, 0, 0, 1);
  click(472, 93);
  check(20240229, 20240301, 0, 2);
  click(472, 93);
  click(140, 213);
  check(20240229, 20240301, 0, 4);
  click(140, 213);
  key(1);
  check(20240229, 20240229, 0, 6);
  puts("dates cui_range_calendar cui_date_range.start cui_date_range.end");
  fixture_start(1);
  idle();
  click(90, 38);
  click(148, 283);
  check(20240229, 0, 0, 1);
  click(480, 163);
  check(20240229, 20240301, 0, 2);
  click(148, 283);
  check(20240229, 20240301, 0, 2);
  fixture_start(4);
  idle();
  click(90, 38);
  click(35, 85);
  check(fixture_value(4), fixture_value(4), 0, 1);
  puts("stay cui_date_range cui_date_range_opts cui_date_range_picker "
       "cui_date_range_picker_ex "
       "cui_date_range_opts.no_presets");
  fixture_start(2);
  idle();
  key(0);
  key(1);
  key(3);
  check(20240201, 20240202, 2359, 0);
  key(5);
  check(20240201, 20240202, 59, 1);
  key(4);
  check(20240201, 20240202, 59, 1);
  key(6);
  click(108, 143);
  check(20240201, 20240202, 2356, 3);
  click(108, 85);
  check(20240201, 20240202, 2356, 3);
  key(5);
  key(4);
  check(20240201, 20240202, 2300, 4);
  key(2);
  key(3);
  check(20240201, 20240202, 2300, 4);
  fixture_start(3);
  idle();
  click(90, 38);
  click(175, 113);
  check(20240201, 20240202, 1200, 1);
  click(108, 85);
  check(20240201, 20240202, 1215, 2);
  click(175, 113);
  check(20240201, 20240202, 15, 3);
  puts("clock cui_time_picker cui_time_picker_ex cui_time_opts.twelve_hour "
       "cui_time_opts.minute_step");
  zx_cui_engine_close(&engine);
  engine = (CuiEngine){0};
}
#endif
