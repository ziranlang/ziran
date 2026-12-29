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
      "choices cui_chip_opts cui_rating cui_chip cui_chip_ex cui_chip_opts.icon "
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
  puts("buttons cui_control_size cui_icon_button cui_icon_button_ex "
       "cui_button_opts.size "
       "cui_button_opts.disabled cui_button_opts.color cui_button_opts.width "
       "cui_button_opts.full_width cui_button_opts.icon cui_button_opts.icon_right "
       "CUI_ICON_PLUS CUI_SIZE_SM CUI_SIZE_MD CUI_SIZE_LG cui_theme.control_sm "
       "cui_theme.control_md cui_theme.control_lg");
}

static void feedback(CuiEngine *e);

static void loading(void);

void widgets(void) {
  loading();
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  cui_set_reduced_motion(e.ui, true);
  cui_set_click_on_press(e.ui, false);
  selection(&e);
  range(&e);
  buttons(&e);
  feedback(&e);
  zx_cui_engine_close(&e);
}

static void feedback(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  cui_theme *theme = cui_theme_get(ui);
  /* Distinguishable, opaque test colors. A neutral badge follows foreground,
     whereas a neutral progress bar follows the filled-control color. */
  const cui_tone tones[] = {CUI_TONE_NEUTRAL, CUI_TONE_INFO,   CUI_TONE_SUCCESS,
                            CUI_TONE_WARNING, CUI_TONE_DANGER, CUI_TONE_ACCENT,
                            CUI_TONE_TEAL,    CUI_TONE_ROSE,   CUI_TONE_VIOLET};
  cui_color *slots[] = {&theme->colors[CUI_TOKEN_CONTROL_ON],
                        &theme->tone_sky,
                        &theme->colors[CUI_TOKEN_SUCCESS],
                        &theme->colors[CUI_TOKEN_WARNING],
                        &theme->colors[CUI_TOKEN_DANGER],
                        &theme->colors[CUI_TOKEN_ACCENT],
                        &theme->tone_teal,
                        &theme->tone_orchid,
                        &theme->tone_violet};
  theme->colors[CUI_TOKEN_FOREGROUND] = CUI_RGB(0x112233);
  theme->colors[CUI_TOKEN_CONTROL_TRACK] = CUI_RGB(0xabcdee);
  for (int i = 0; i < 9; i++) {
    *slots[i] = (cui_color){20 + 20 * i, 40, 80, 255};
  }
  for (int i = 0; i < 9; i++) {
    begin(e);
    cui_progress(ui, .25f, .tone = tones[i], .width = CUI_PX(200), .height = 12);
    end(e);
    for (int x = 6; x < 194; x++) {
      unsigned char *p = pixels[6][x];
      if (x < 48) {
        assert(p[0] == 20 + 20 * i && p[1] == 40 && p[2] == 80);
      }
      if (x > 51) {
        assert(p[0] == 0xab && p[1] == 0xcd && p[2] == 0xee);
      }
    }
    assert(pixels[12][20][1] == 255 && pixels[6][201][1] == 255);
    begin(e);
    cui_badge(ui, "Test", .tone = tones[i], .solid = true, .size = CUI_SIZE_LG,
              .dot = true);
    end(e);
    assert(pixels[13][4][0] == (i ? 20 + 20 * i : 0x11));
    assert(pixels[13][11][1] == 255 && pixels[13][16][1] < 100);
    assert(pixels[25][12][1] < 100 && pixels[26][12][1] == 255);
  }
  puts("tones cui_tone cui_progress_opts cui_badge_opts cui_progress cui_progress_ex "
       "cui_progress_opts.tone "
       "cui_progress_opts.height cui_progress_opts.width CUI_TOKEN_CONTROL_TRACK "
       "CUI_TOKEN_CONTROL_ON cui_badge cui_badge_ex cui_badge_opts.tone "
       "cui_badge_opts.size cui_badge_opts.dot cui_badge_opts.solid CUI_TONE_NEUTRAL "
       "CUI_TONE_INFO CUI_TONE_SUCCESS CUI_TONE_WARNING CUI_TONE_DANGER "
       "CUI_TONE_ACCENT CUI_TONE_TEAL CUI_TONE_ROSE CUI_TONE_VIOLET cui_theme.tone_sky "
       "cui_theme.tone_teal cui_theme.tone_orchid cui_theme.tone_violet");
  for (int f = 0; f < 3; f++) {
    begin(e);
    cui_progress(ui, .5f, .width = CUI_PX(200), .label = f == 1 ? NULL : "Transfer",
                 .show_value = f > 0);
    end(e);
    assert((ink(0, 0, 70, 20) > 5) == (f != 1));
    assert((ink(140, 0, 200, 20) > 5) == (f > 0));
  }
  for (int f = 0; f < 2; f++) {
    begin(e);
    cui_progress(ui, 0, .width = CUI_PX(200), .height = 16, .tone = CUI_TONE_SUCCESS,
                 .dither = true, .indeterminate = true);
    end(e);
    assert(!ink(0, 0, 20, 16) && !ink(180, 0, 200, 16));
    assert(ink(90, 0, 110, 16) > 200);
    int edge = ink(50, 0, 70, 16);
    assert(edge > 0 && edge < 200);
    assert(!cui_needs_redraw(ui));
  }
  puts("progress cui_progress_opts.label cui_progress_opts.show_value "
       "cui_progress_opts.dither cui_progress_opts.indeterminate");
}

static int colored(int channel, int x0, int y0, int x1, int y1) {
  int n = 0;
  for (int y = y0; y < y1; y++) {
    for (int x = x0; x < x1; x++) {
      const unsigned char *p = pixels[y][x];
      n += p[channel] > p[(channel + 1) % 3] + 40 &&
           p[channel] > p[(channel + 2) % 3] + 40;
    }
  }
  return n;
}

static void loading(void) {
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  cui_ctx *ui = e.ui;
// Reduced-motion reference areas at 64 px. The two half-plane counts
// distinguish direction and placement even for similarly sized glyphs.
#define STYLE(s, r, b, t, l)                                                           \
  {                                                                                    \
    CUI_SPINNER_##s, "CUI_SPINNER_" #s, r, b, t, l                                     \
  }

  static const struct {
    cui_spinner_style style;
    const char *name;
    int ink, track, top, left;
  } variants[] = {
      STYLE(ARC, 1373, 0, 658, 658),         STYLE(COMET, 528, 832, 396, 344),
      STYLE(DOT_MATRIX, 728, 472, 428, 440), STYLE(FILL_DRAIN, 2036, 1900, 232, 1020),
      STYLE(RADAR, 504, 344, 12, 352),       STYLE(RIPPLE, 616, 0, 296, 312),
      STYLE(UPLOAD, 292, 0, 148, 148),       STYLE(DOWNLOAD, 296, 0, 148, 152),
      STYLE(TRANSFER, 640, 0, 320, 316),     STYLE(ORBIT, 280, 0, 72, 192),
      STYLE(BOUNCE, 480, 0, 416, 228),       STYLE(SCAN, 612, 364, 316, 320),
      STYLE(PULSE, 1152, 0, 568, 592),       STYLE(SPIRAL, 1092, 0, 544, 556),
      STYLE(PLASMA, 1532, 2340, 852, 780)};

#undef STYLE
  for (int i = 0; i < 15; i++) {
    begin(&e);
    cui_theme_get(ui)->motion = 0;
    cui_spinner(ui, 64, .style = variants[i].style, .color = CUI_RGB(0xff0000),
                .track = CUI_RGB(0x0000ff));
    end(&e);
    assert(colored(0, 0, 0, 240, 64) == variants[i].ink);
    assert(colored(2, 0, 0, 240, 64) == variants[i].track);
    assert(colored(0, 0, 0, 240, 32) == variants[i].top);
    assert(colored(0, 0, 0, 120, 64) == variants[i].left);
    printf("spinner-area %s\n", variants[i].name);
  }
  puts("spinner-colors cui_spinner cui_spinner_ex cui_spinner_style cui_spinner_opts "
       "cui_spinner_opts.style cui_spinner_opts.color cui_spinner_opts.track");
  for (int i = 0; i < 2; i++) {
    begin(&e);
    cui_theme_get(ui)->motion = 0;
    cui_skeleton_group(ui, .width = CUI_PX(130), .gap = 14, .dither = i) {
      cui_skeleton(ui, CUI_FILL, 16);
      cui_skeleton(ui, CUI_PCT(50), 12);
    }
    end(&e);
    assert(pixels[8][129][0] < 250 && pixels[8][130][0] == 255);
    assert(pixels[36][60][0] < 250 && pixels[36][68][0] == 255);
    for (int y = 16; y < 30; y++) {
      assert(pixels[y][32][0] == 255);
    }
    assert(pixels[30][32][0] < 250 && pixels[42][32][0] == 255);
    assert((pixels[8][40][0] < 220) == i);
  }
  puts("skeleton-spacing cui_skeleton cui_skeleton_group cui_skeleton_group_begin_ex "
       "cui_skeleton_group_end cui_skeleton_group_opts cui_skeleton_group_opts.width "
       "cui_skeleton_group_opts.gap cui_skeleton_group_opts.dither");
  for (int f = 0; f < 100; f++) {
    begin(&e);
    cui_theme_get(ui)->motion = 0;
    cui_status status = f == 0   ? CUI_STATUS_IDLE
                        : f == 1 ? CUI_STATUS_BUSY
                                 : CUI_STATUS_SUCCESS;
    bool shown =
        cui_status_spinner(ui, "save", status, .size = 48, .color = CUI_RGB(0x0000ff));
    bool retained =
        cui_status_spinner(ui, "retry", f < 2 ? CUI_STATUS_IDLE : CUI_STATUS_ERROR,
                           .size = 32, .keep = true);
    end(&e);
    assert(retained == (f >= 2));
    if (f == 0) {
      assert(!shown && !colored(2, 0, 0, 240, 48));
    }
    if (f == 1) {
      assert(shown && colored(2, 0, 0, 240, 48) > 50 &&
             colored(2, 0, 30, 240, 48) > 10);
    }
    if (f == 2 || f == 99) {
      assert(shown == (f == 2));
      assert((colored(1, 0, 0, 240, 48) > 50) == shown);
      assert(colored(0, 0, 48, 240, 100) > 50);
    }
  }
  puts("status-lifetime cui_status cui_status_spinner cui_status_spinner_ex "
       "cui_status_spinner_opts cui_status_spinner_opts.color "
       "cui_status_spinner_opts.size cui_status_spinner_opts.keep CUI_STATUS_IDLE "
       "CUI_STATUS_BUSY CUI_STATUS_SUCCESS CUI_STATUS_ERROR");
  zx_cui_engine_close(&e);
}
