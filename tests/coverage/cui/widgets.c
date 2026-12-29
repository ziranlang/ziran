#include "engine.h"
#include <assert.h>
#include <stdio.h>

/* Each scenario uses the same physical surface across redraws. */
static unsigned char pixels[144][240][4];

static void end(CuiEngine *e) {
  zx_cui_engine_end(e);
  zx_cui_engine_render(e, pixels, 240, 144, 960);
}

static void begin(CuiEngine *e) {
  zx_cui_engine_begin(e, 240, 144, .03125f, false);
}

static void click(CuiEngine *e, int frame, int x, int y) {
  if (frame) {
    zx_cui_engine_pointer(
        e, &(CuiPointerEvent){.action = frame % 2 ? CUI_POINTER_DOWN : CUI_POINTER_UP,
                              .has_position = true,
                              .x = x,
                              .y = y});
  }
  begin(e);
}

static int ink(int x1, int y1, int x2, int y2) {
  int count = 0;
  for (int y = y1; y < y2; y++) {
    for (int x = x1; x < x2; x++) {
      if (pixels[y][x][1] < 170) {
        count++;
      }
    }
  }
  return count;
}

static void selection(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  int stars = 0;
  for (int f = 0; f < 7; f++) {
    click(e, f, f < 5 ? 60 : 108, 11);
    bool changed = cui_rating(ui, "rating", &stars, 5);
    end(e);
    assert(stars == (f < 2   ? 0
                     : f < 4 ? 3
                     : f < 6 ? 0
                             : 5) &&
           changed == (f > 0 && !(f % 2)));
  }
  bool on = false;
  float plain = 0;
  for (int f = 0; f < 7; f++) {
    click(e, f, 15, 15);
    bool changed = cui_chip(ui, "Saved", &on, .icon = f ? CUI_ICON_PLUS : NULL,
                            .disabled = f == 3 || f == 4);
    cui_id id = cui_last_id(ui);
    end(e);
    float w = cui_get_rect(ui, id).w;
    if (!f) {
      plain = w;
    } else {
      assert(w > plain + 12);
    }
    assert(on == (f >= 2 && f < 6) && changed == (f == 2 || f == 6));
  }
  for (int f = 0; f < 6; f++) {
    click(e, f < 5 ? f : 0, 100, 28);
    bool changed = cui_control_tile(ui, "Lamp", &on, .detail = f ? "Living room" : NULL,
                                    .wide = f != 5, .width = CUI_PX(192),
                                    .color = CUI_RGB(0x2040ff));
    cui_id id = cui_last_id(ui);
    end(e);
    cui_rect r = cui_get_rect(ui, id);
    assert(r.w == 192 && (f == 5 ? r.h >= 112 : r.h < 90));
    assert(changed == (f == 2 || f == 4) && on == (f == 2 || f == 3));
    unsigned char *p = pixels[30][174];
    assert((p[2] > p[0] + 100) == on);
    if (f == 0) {
      assert(!ink(90, 34, 144, 53));
    }
    if (f == 1) {
      assert(ink(90, 34, 144, 53) > 5);
    }
  }
  puts(
      "choices cui_rating cui_chip cui_chip_ex cui_chip_opts.icon "
      "cui_chip_opts.disabled cui_control_tile cui_control_tile_ex cui_tile_opts.width "
      "cui_tile_opts.wide cui_tile_opts.color cui_tile_opts.detail");
}

static void range(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  const cui_key keys[] = {CUI_KEY_NONE, CUI_KEY_END,   CUI_KEY_SPACE, CUI_KEY_HOME,
                          CUI_KEY_END,  CUI_KEY_SPACE, CUI_KEY_HOME};
  const float lows[] = {25, 75, 75, 75, 75, 75, 0},
              highs[] = {75, 75, 75, 75, 100, 100, 100};
  float lo = 25, hi = 75;
  cui_id track = 0;
  for (int f = 0; f < 7; f++) {
    if (f) {
      cui_focus_id(ui, track);
      cui_input_key(ui, keys[f], true, 0);
      cui_input_key(ui, keys[f], false, 0);
    }
    begin(e);
    bool changed = cui_range_slider(ui, "Limits", &lo, &hi, 0, 100);
    track = cui_last_id(ui);
    end(e);
    assert(lo == lows[f] && hi == highs[f] && changed == (f == 1 || f == 4 || f == 6));
  }
  float value = 25;
  int digits = 0;
  for (int f = 0; f < 5; f++) {
    click(e, f < 3 ? 0 : f, 190, 36);
    bool changed = cui_slider(ui, "Volume", &value, 0, 100, .width = CUI_PX(200),
                              .disabled = f >= 3, .show_value = f > 0,
                              .format = f == 2 ? "%.3f" : "%.0f");
    end(e);
    assert(!changed && value == 25);
    int n = ink(130, 0, 200, 21);
    if (!f) {
      assert(!n);
    }
    if (f == 1) {
      digits = n;
      assert(digits > 5);
    }
    if (f == 2) {
      assert(n > digits * 2);
    }
  }
  puts("thumbs cui_range_slider CUI_KEY_SPACE cui_slider cui_slider_opts.disabled "
       "cui_slider_opts.show_value cui_slider_opts.format");
}

static void buttons(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  cui_control_size sizes[] = {CUI_SIZE_SM, CUI_SIZE_MD, CUI_SIZE_LG};
  int heights[] = {30, 36, 44};
  for (int i = 0; i < 3; i++) {
    for (int f = 0; f < 5; f++) {
      click(e, f, 12, 14);
      bool hit = cui_icon_button(ui, CUI_ICON_PLUS, .size = sizes[i], .disabled = f > 2,
                                 .color = CUI_RGB(0xff0000), .tooltip = "Add");
      cui_id id = cui_last_id(ui);
      end(e);
      cui_rect r = cui_get_rect(ui, id);
      assert(r.w == heights[i] && r.h == heights[i] && hit == (f == 2));
      if (!f) {
        int mid = heights[i] / 2;
        assert(pixels[mid][mid][0] > 200 && pixels[mid][mid][1] < 150);
        assert(ink(mid - 2, mid - 6, mid + 2, mid + 6) > 6 &&
               ink(mid - 6, mid - 2, mid + 6, mid + 2) > 6);
      }
    }
  }
  cui_theme *t = cui_theme_get(ui);
  t->control_sm = 26;
  t->control_md = 38;
  t->control_lg = 48;
  for (int i = 0; i < 3; i++) {
    begin(e);
    cui_button(ui, "Save", .size = sizes[i], .full_width = i == 0, .width = CUI_PX(160),
               .icon = i == 1 ? CUI_ICON_PLUS : NULL,
               .icon_right = i == 2 ? CUI_ICON_PLUS : NULL);
    cui_id id = cui_last_id(ui);
    end(e);
    cui_rect r = cui_get_rect(ui, id);
    assert(r.w == (i ? 160 : 240) && r.h == (i == 0 ? 26 : i == 1 ? 38 : 48));
    if (i == 1) {
      assert(ink(45, 5, 61, 32) > 5);
    }
    if (i == 2) {
      assert(ink(100, 5, 120, 40) > 5);
    }
  }
  puts("buttons cui_icon_button cui_icon_button_ex cui_button_opts.size "
       "cui_button_opts.disabled cui_button_opts.color cui_button_opts.width "
       "cui_button_opts.full_width cui_button_opts.icon cui_button_opts.icon_right "
       "CUI_ICON_PLUS CUI_SIZE_SM CUI_SIZE_MD CUI_SIZE_LG cui_theme.control_sm "
       "cui_theme.control_md cui_theme.control_lg");
}

void widgets(void) {
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  cui_set_reduced_motion(e.ui, true);
  cui_set_click_on_press(e.ui, false);
  selection(&e);
  range(&e);
  buttons(&e);
  zx_cui_engine_close(&e);
}
