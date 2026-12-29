#include "engine.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static void key(cui_ctx *ui, cui_key k) {
  cui_input_key(ui, k, true, 0);
  cui_input_key(ui, k, false, 0);
}

static void point(CuiEngine *e, CuiPointerAction action, int x, int y) {
  zx_cui_engine_pointer(
      e, &(CuiPointerEvent){.action = action, .has_position = true, .x = x, .y = y});
}

static void toggles(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  const char *labels[] = {"Bold", "Italic", "Add"};
  const char *icons[] = {CUI_ICON_BOLD, CUI_ICON_ITALIC, CUI_ICON_PLUS};
  bool on[] = {false, false, false};
  const int masks[] = {0, 0, 1, 1, 3, 3, 3, 2, 2, 2, 2, 2, 4, 4, 4};
  cui_id first = 0;
  for (int f = 0; f < 15; f++) {
    if (f >= 1 && f <= 4) {
      point(e, f % 2 ? CUI_POINTER_DOWN : CUI_POINTER_UP, f < 3 ? 15 : 47, 15);
    }
    if (f == 5 || f == 8) {
      key(ui, CUI_KEY_LEFT);
    }
    if (f == 7 || f == 10 || f == 12 || f == 14) {
      key(ui, CUI_KEY_SPACE);
    }
    if (f == 9 || f == 11) {
      key(ui, CUI_KEY_RIGHT);
    }
    zx_cui_engine_begin(e, 240, 80, .016f, false);
    cui_push_disabled(ui, f == 14);
    bool changed =
        cui_toggle_group(ui, "styles", labels, 3, on, .icons = icons, .icon_only = true,
                         .size = CUI_SIZE_SM, .exclusive = f >= 10);
    cui_pop_disabled(ui);
    zx_cui_engine_end(e);
    int mask = on[0] + 2 * on[1] + 4 * on[2];
    if (mask != masks[f]) {
      fprintf(stderr, "toggle frame %d got %d expected %d\n", f, mask, masks[f]);
    }
    assert(mask == masks[f] && changed == (f && masks[f] != masks[f - 1]));
    if (f == 2) {
      first = cui_focused_id(ui);
    }
    if (f == 6) {
      assert(first && cui_focused_id(ui) == first);
    }
  }
  puts("styles cui_toggle_group cui_toggle_group_ex cui_toggle_group_opts.icons "
       "cui_toggle_group_opts.icon_only cui_toggle_group_opts.size "
       "cui_toggle_group_opts.exclusive");
}

static void confirm(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  unsigned char image[80][240][4];
  cui_id id = 0;
  float resting = 0;
  for (int f = 0; f < 12; f++) {
    if (f == 1 || f == 5 || f == 8 || f == 10) {
      point(e, CUI_POINTER_DOWN, 20, 15);
    }
    if (f == 2 || f == 6 || f == 9 || f == 11) {
      point(e, CUI_POINTER_UP, 20, 15);
    }
    zx_cui_engine_begin(e, 240, 80, f == 4 ? .5f : .03125f, false);
    bool fired = cui_confirm_button(
        ui, "Delete##file", .confirm_label = "Erase forever", .timeout = .5f,
        .size = CUI_SIZE_LG, .variant = CUI_BUTTON_OUTLINE, .icon = CUI_ICON_X);
    assert(fired == (f == 9));
    cui_id current = cui_last_id(ui);
    if (!f) {
      id = current;
    }
    assert(current == id);
    zx_cui_engine_end(e);
    cui_rect r = cui_get_rect(ui, id);
    if (!f) {
      resting = r.w;
    }
    assert(r.h == 44);
    if (f == 2) {
      assert(cui_next_wakeup(ui) == .5f);
    }
    zx_cui_engine_render(e, image, 240, 80, 960);
    unsigned char *p = image[22][7];
    if (f == 3 || f == 7) {
      assert(r.w > resting + 40 && p[0] > p[1] + 60 && p[0] > p[2] + 60);
    } else if (f == 0 || f == 4 || f == 10) {
      assert(r.w == resting && abs((int)p[0] - p[1]) < 20);
    }
  }
  puts("delete cui_confirm_button cui_confirm_button_ex cui_confirm_opts.confirm_label "
       "cui_confirm_opts.timeout cui_confirm_opts.size cui_confirm_opts.variant "
       "CUI_BUTTON_OUTLINE CUI_BUTTON_DANGER");
}

void actions(void) {
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  cui_set_reduced_motion(e.ui, true);
  cui_set_click_on_press(e.ui, false);
  toggles(&e);
  confirm(&e);
  zx_cui_engine_close(&e);
}
