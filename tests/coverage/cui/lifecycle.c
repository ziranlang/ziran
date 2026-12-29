#include "engine.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void startup(void) {
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  unsigned char rgba[16][32][4];
  cui_theme_get(e.ui)->motion = 1.5f;
  for (int i = 0; i < 4; ++i) {
    if (i == 2) {
      cui_set_reduced_motion(e.ui, true);
    }
    zx_cui_engine_begin(&e, 32, 16, i ? 1.f / 60 : 0, i == 0 || i == 3);
    zx_cui_engine_end(&e);
    assert(cui_theme_get(e.ui)->motion == (i < 2 ? 1.5f : 0));
    assert(zx_cui_engine_render(&e, rgba, 32, 16, 128));
    cui_color bg = cui_get_draw_data(e.ui)->clear_color;
    for (int y = 0; y < 16; y++) {
      for (int x = 0; x < 32; x++) {
        unsigned char *p = rgba[y][x];
        assert(p[0] == bg.r && p[1] == bg.g && p[2] == bg.b && p[3] == 255);
        for (int c = 0; c < 3; c++) {
          if (i == 1) {
            assert(p[c] > 25 && p[c] < 200);
          } else if (i == 2) {
            assert(p[c] > 230);
          } else {
            assert(p[c] < 40);
          }
        }
      }
    }
  }
  zx_cui_engine_close(&e);
  puts("startup cui_draw_data.clear_color cui_theme_get cui_theme.motion "
       "cui_set_reduced_motion");
}

static int released;

static void release_row(cui_ctx *ui, void *data) {
  int row = *(int *)data;
  assert(ui && (row == 1 || row == 2) && !(released & row));
  released |= row;
}

static void cursor(void *user, cui_cursor value) {
  *(cui_cursor *)user = value;
}

static void rows(void) {
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  cui_ctx *ui = e.ui;
  cui_cursor observed = CUI_CURSOR_ARROW;
  cui_platform_iface platform = {.user = &observed, .set_cursor = cursor};
  cui_set_platform(ui, &platform);
  cui_cursor requests[] = {CUI_CURSOR_HAND,      CUI_CURSOR_TEXT,
                           CUI_CURSOR_RESIZE_EW, CUI_CURSOR_RESIZE_NS,
                           CUI_CURSOR_MOVE,      CUI_CURSOR_NOT_ALLOWED,
                           CUI_CURSOR_ARROW};
  for (int f = 0; f < 7; ++f) {
    zx_cui_engine_begin(&e, 120, 40, 1.f / 60, false);
    assert(cui_get_cursor(ui) == CUI_CURSOR_ARROW);
    if (f != 6) {
      cui_set_cursor(ui, requests[f + 1]);
      cui_set_cursor(ui, requests[f]);
      cui_set_cursor(ui, CUI_CURSOR_COUNT);
    }
    assert(cui_get_cursor(ui) == requests[f]);
    char label[] = "été 水";
    char *saved = cui_frame_strdup(ui, label);
    memset(label, 0, sizeof label);
    assert(!cui_frame_alloc(ui, 0) && !cui_frame_alloc(NULL, 4));
    char *tmp = cui_frame_alloc(ui, 256);
    assert(tmp);
    memset(tmp, 'x', 256);
    assert(!strcmp(saved, "été 水"));
    cui_id root = cui_make_id(ui, "entry");
    cui_id_scope(ui, "rows") {
      cui_id list = cui_make_id(ui, "entry");
      assert(list != root);
      for (int i = 0; i < 2; ++i) {
        int row = 1 + (i ^ (f & 1));
        cui_push_id_int(ui, row);
        cui_id key = cui_make_id(ui, "entry");
        assert(key != list && key != root);
        int *stored = cui_state(ui, key, sizeof *stored);
        if (!f) {
          assert(*stored == 0);
          *stored = row;
          cui_state_on_free(ui, key, release_row);
        } else {
          assert(*stored == row);
        }
        cui_pop_id(ui);
        assert(cui_make_id(ui, "entry") == list);
      }
    }
    assert(cui_make_id(ui, "entry") == root);
    zx_cui_engine_end(&e);
    assert(observed == requests[f] && !released);
  }
  zx_cui_engine_close(&e);
  assert(released == 3);
  puts("rows cui_id cui_frame_alloc cui_frame_strdup cui_state cui_state_on_free "
       "cui_make_id "
       "cui_id_scope cui_push_id cui_push_id_int cui_pop_id");
  puts("cursor cui_cursor cui_set_platform cui_platform_iface.user "
       "cui_platform_iface.set_cursor "
       "cui_set_cursor cui_get_cursor CUI_CURSOR_ARROW CUI_CURSOR_HAND CUI_CURSOR_TEXT "
       "CUI_CURSOR_RESIZE_EW CUI_CURSOR_RESIZE_NS CUI_CURSOR_MOVE "
       "CUI_CURSOR_NOT_ALLOWED CUI_CURSOR_COUNT");
}

static void scheduling(void) {
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  cui_ctx *ui = e.ui;
  float last = 0, spring = 0;
  bool overshot = false;
  for (int f = 0; f <= 120; f++) {
    zx_cui_engine_begin(&e, 120, 40, 1.f / 60, false);
    float value = cui_animate(ui, cui_make_id(ui, "progress"), f != 0);
    spring = cui_animate_spring(ui, cui_make_id(ui, "bounce"), f != 0, .4f, .5f);
    if (!f) {
      assert(value == 0 && spring == 0);
    }
    if (f == 1) {
      assert(value > 0 && value < 1 && spring > 0 && spring < 1);
    }
    assert(value >= last && value <= 1);
    last = value;
    if (spring > 1) {
      overshot = true;
    }
    zx_cui_engine_end(&e);
    if (f == 1) {
      assert(cui_needs_redraw(ui));
    }
  }
  assert(overshot && spring == 1 && last == 1 && !cui_needs_redraw(ui));
  cui_set_reduced_motion(ui, true);
  zx_cui_engine_begin(&e, 120, 40, 1.f / 60, false);
  assert(cui_animate(ui, cui_make_id(ui, "progress"), 0) == 0);
  assert(cui_animate_spring(ui, cui_make_id(ui, "bounce"), 0, .4f, .5f) == 0);
  cui_request_wakeup(ui, .5f);
  cui_request_wakeup(ui, .125f);
  cui_request_wakeup(ui, .25f);
  zx_cui_engine_end(&e);
  assert(!cui_needs_redraw(ui) && cui_next_wakeup(ui) == .125f);
  zx_cui_engine_begin(&e, 120, 40, .125f, false);
  assert(cui_next_wakeup(ui) < 0);
  cui_request_redraw(ui);
  zx_cui_engine_end(&e);
  assert(cui_needs_redraw(ui));
  zx_cui_engine_close(&e);
  puts("timers cui_animate cui_animate_spring cui_request_redraw cui_needs_redraw "
       "cui_request_wakeup cui_next_wakeup");
}

static void typing(void) {
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  unsigned char pixels[48][160][4];
  int previous = 0;
  for (int f = 0; f < 8; f++) {
    if (f == 7) {
      cui_set_reduced_motion(e.ui, true);
    }
    zx_cui_engine_begin(&e, 160, 48, .125f, false);
    const char *text = f < 5 ? "WéM" : f == 5 ? "WéM!" : "Test";
    bool done = cui_typewriter(e.ui, "line", text, .speed = 8, .delay = .25f,
                               .color = CUI_RGB(0xff0000));
    assert(done == (f == 4 || f == 5 || f == 7));
    zx_cui_engine_end(&e);
    if (f < 2) {
      assert(cui_next_wakeup(e.ui) == .25f - f * .125f);
    }
    zx_cui_engine_render(&e, pixels, 160, 48, 640);
    int ink = 0;
    for (int y = 0; y < 48; y++) {
      for (int x = 0; x < 160; x++) {
        unsigned char *p = pixels[y][x];
        if (p[0] > 200 && p[1] < 180 && p[2] < 180) {
          ink++;
        }
      }
    }
    if (f < 2 || f == 6) {
      assert(!ink);
    } else {
      assert(ink > previous);
    }
    previous = ink;
  }
  zx_cui_engine_close(&e);
  puts("typing cui_typewriter cui_typewriter_ex cui_text_fx_opts.speed "
       "cui_text_fx_opts.delay cui_text_fx_opts.color");
}

void lifecycle(void) {
  startup();
  rows();
  scheduling();
  typing();
}
