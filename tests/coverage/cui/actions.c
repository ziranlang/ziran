#include "engine.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
  puts("styles cui_toggle_group_opts cui_toggle_group cui_toggle_group_ex "
       "cui_toggle_group_opts.icons "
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
  puts("delete cui_confirm_opts cui_confirm_button cui_confirm_button_ex "
       "cui_confirm_opts.confirm_label "
       "cui_confirm_opts.timeout cui_confirm_opts.size cui_confirm_opts.variant "
       "CUI_BUTTON_OUTLINE CUI_BUTTON_DANGER");
}

/* The first three rows fill the 300-point viewport. The compact bar
   occupies 240 points, with three equal hit targets. */
static void navigation(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  const char *items[] = {"One", "Two", "Three"};
  const cui_tab_bar_item tabs[] = {
      {.label = "One", .icon = CUI_ICON_PLUS},
      {.label = "Two", .icon = CUI_ICON_CHECK, .badge = 12},
      {.label = "Three", .icon = CUI_ICON_X}};
  const int expected[] = {0, 0, 2, 2, 1, 0, 0, 1};
  const char *ids[] = {"segments", "pills", "underline", "bar"};
  for (int kind = 0; kind < 4; kind++) {
    int index = 0;
    const char *id = ids[kind];
    for (int f = 0; f < 8; f++) {
      if (f == 1 || f == 2) {
        point(e, f == 1 ? CUI_POINTER_DOWN : CUI_POINTER_UP, kind == 3 ? 200 : 250, 15);
      }
      if (f >= 3) {
        key(ui, f == 3 || f == 7 ? CUI_KEY_RIGHT : CUI_KEY_LEFT);
      }
      zx_cui_engine_begin(e, 300, 100, .016f, false);
      bool changed;
      if (!kind) {
        changed = cui_segmented(ui, id, items, 3, &index, .full_width = true,
                                .size = CUI_SIZE_LG);
      } else if (kind == 3) {
        changed = cui_tab_bar(ui, id, tabs, 3, &index, .width = CUI_PX(240),
                              .labels_on_selected_only = true);
      } else {
        changed = cui_tabs(ui, id, items, 3, &index, .full_width = true,
                           .variant = kind == 1 ? CUI_TABS_PILL : CUI_TABS_UNDERLINE);
      }
      zx_cui_engine_end(e);
      if (index != expected[f]) {
        fprintf(stderr, "%s frame %d index %d\n", id, f, index);
      }
      assert(index == expected[f] && changed == (f && index != expected[f - 1]));
      cui_rect r = cui_get_rect(ui, cui_make_id(ui, id));
      assert(r.w == (kind == 3 ? 240 : 300));
      if (!kind) {
        assert(r.h == 44);
      }
    }
  }
  puts("navigation cui_segmented_opts cui_tabs_opts cui_tabs_variant cui_segmented "
       "cui_segmented_ex cui_segmented_opts.full_width "
       "cui_segmented_opts.size cui_tabs cui_tabs_ex cui_tabs_opts.variant "
       "cui_tabs_opts.full_width CUI_TABS_PILL CUI_TABS_UNDERLINE cui_tab_bar "
       "cui_tab_bar_ex cui_tab_bar_opts.width");
}

static void seek(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  float progress = .5f;
  const int positions[] = {0, 40, 120, 200, -20, 35, 0};
  const float expected[] = {.5f, .25f, .75f, 1, 0, 0, .05f};
  unsigned char image[64][240][4];
  for (int f = 0; f < 7; f++) {
    if (f >= 1 && f <= 5) {
      point(e,
            f == 1   ? CUI_POINTER_DOWN
            : f == 5 ? CUI_POINTER_UP
                     : CUI_POINTER_MOVE,
            positions[f], 20);
    }
    if (f == 6) {
      key(ui, CUI_KEY_RIGHT);
    }
    zx_cui_engine_begin(e, 240, 64, .016f, false);
    float peaks[] = {1, .5f, .25f, .75f, 1, .25f, .5f, 1};
    bool changed =
        cui_waveform(ui, "audio", peaks, 8, &progress, .width = CUI_PX(160),
                     .height = 40, .bar = 12, .gap = 8, .color = CUI_RGB(0xff0000));
    assert(progress == expected[f] && changed == (f && expected[f] != expected[f - 1]));
    cui_id id = cui_last_id(ui);
    memset(peaks, 0, sizeof peaks);
    zx_cui_engine_end(e);
    cui_rect r = cui_get_rect(ui, id);
    assert(r.w == 160 && r.h == 40);
    zx_cui_engine_render(e, image, 240, 64, 960);
    for (int k = 0; k < 8; k++) {
      int x = k * 20 + 10;
      unsigned char *p = image[20][x];
      assert((p[0] == 255 && !p[1] && !p[2]) == (x <= 160 * expected[f]));
      assert(image[20][x + 8][1] > 240);
    }
    if (!f) {
      assert(image[5][10][1] == 0 && image[5][30][1] == 255);
    }
  }
  puts("seek cui_waveform_opts cui_waveform cui_waveform_ex cui_waveform_opts.width "
       "cui_waveform_opts.height cui_waveform_opts.bar cui_waveform_opts.gap "
       "cui_waveform_opts.color");
}

static void splitters(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  const int pos[] = {0, 0, 100, -20, 260, 120, 40};
  const int widths[] = {100, 100, 100, 40, 140, 120, 120};
  for (int vertical = 0; vertical < 2; vertical++) {
    float ratio = .5f;
    for (int i = 0; i < 7; i++) {
      if (i >= 2) {
        point(e,
              i == 2   ? CUI_POINTER_DOWN
              : i == 6 ? CUI_POINTER_UP
                       : CUI_POINTER_MOVE,
              vertical ? 30 : pos[i], vertical ? pos[i] : 30);
      }
      zx_cui_engine_begin(e, 240, 240, .016f, false);
      cui_split(ui, vertical ? "horizontal-rule" : "vertical-rule", &ratio,
                .vertical = vertical, .width = CUI_PX(201), .height = CUI_PX(201),
                .min_first = 40, .min_second = 60) {
        cui_box(ui, .id = "first", .width = CUI_FILL, .height = CUI_FILL) {
        }
        cui_split_next(ui);
        cui_box(ui, .id = "second", .width = CUI_FILL, .height = CUI_FILL) {
        }
      }
      zx_cui_engine_end(e);
      cui_rect a = cui_get_rect(ui, cui_make_id(ui, "first")),
               b = cui_get_rect(ui, cui_make_id(ui, "second"));
      assert(fabsf(ratio * 200 - widths[i]) < .001f);
      assert(fabsf((vertical ? a.h : a.w) - widths[i]) < .01f);
      assert(fabsf((vertical ? b.y : b.x) - widths[i] - 1) < .01f);
      assert(fabsf((vertical ? b.h : b.w) + widths[i] - 200) < .01f);
    }
  }
  puts("divider cui_split_opts cui_split cui_split_begin cui_split_next cui_split_end "
       "cui_split_opts.vertical cui_split_opts.width cui_split_opts.height "
       "cui_split_opts.min_first cui_split_opts.min_second");
}

static void faces(void);

void actions(void) {
  faces();
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  cui_set_reduced_motion(e.ui, true);
  cui_set_click_on_press(e.ui, false);
  toggles(&e);
  confirm(&e);
  navigation(&e);
  seek(&e);
  splitters(&e);
  zx_cui_engine_close(&e);
}

/* Compare two independently initialized first frames at identical times.
   A second baseline rejects changes due to rendering or state drift. */
typedef unsigned char Face[100][320][4];

static void face_begin(CuiEngine *e) {
  *e = (CuiEngine){0};
  assert(zx_cui_engine_init(e));
  cui_set_reduced_motion(e->ui, true);
  zx_cui_engine_begin(e, 320, 100, .016f, false);
}

static void face_end(CuiEngine *e, Face pixels) {
  zx_cui_engine_end(e);
  zx_cui_engine_render(e, pixels, 320, 100, 1280);
  zx_cui_engine_close(e);
}

static void faces(void) {
  static Face images[3];
  CuiEngine e;
  const char *items[] = {"Save as", "Export"};
  char empty[32] = "";
  float value = 37.5f;
  double amount = 1234.567;
  cui_key_combo combo = {0};
#define CHECK_FACE(type, field, setting, draw)                                         \
  do {                                                                                 \
    for (int frame = 0; frame < 3; frame++) {                                          \
      face_begin(&e);                                                                  \
      cui_ctx *ui = e.ui;                                                              \
      type opts = {0};                                                                 \
      if (frame == 1)                                                                  \
        opts.field = (setting);                                                        \
      draw;                                                                            \
      face_end(&e, images[frame]);                                                     \
    }                                                                                  \
    assert(!memcmp(images[0], images[2], sizeof(Face)));                               \
    int changed = 0;                                                                   \
    for (int y = 0; y < 100; y++)                                                      \
      for (int x = 0; x < 320; x++)                                                    \
        changed += memcmp(images[0][y][x], images[1][y][x], 4) != 0;                   \
    if (changed < 12)                                                                  \
      fprintf(stderr, "%s.%s changed %d pixels\n", #type, #field, changed);            \
    assert(changed >= 12);                                                             \
    puts("face-" #field " " #type "." #field);                                         \
  } while (0)
#define STATUS(field, v, s)                                                            \
  CHECK_FACE(cui_status_button_opts, field, v,                                         \
             cui_status_button(ui, "Save", s, .field = opts.field))
  STATUS(busy_label, "Writing document", CUI_STATUS_BUSY);
  STATUS(success_label, "Saved locally", CUI_STATUS_SUCCESS);
  STATUS(error_label, "Disk full", CUI_STATUS_ERROR);
  STATUS(icon, CUI_ICON_PLUS, CUI_STATUS_IDLE);
  STATUS(size, CUI_SIZE_LG, CUI_STATUS_IDLE);
  STATUS(variant, CUI_BUTTON_OUTLINE, CUI_STATUS_IDLE);
#define SPLIT(field, v)                                                                \
  CHECK_FACE(cui_split_button_opts, field, v,                                          \
             cui_split_button(ui, "Save", items, 2, .field = opts.field))
  SPLIT(size, CUI_SIZE_SM);
  SPLIT(variant, CUI_BUTTON_DANGER);
  SPLIT(icon, CUI_ICON_PLUS);
  SPLIT(disabled, true);
#define MONEY(field, v)                                                                \
  CHECK_FACE(cui_money_opts, field, v,                                                 \
             cui_money_input(ui, "pay", &amount, .field = opts.field))
  MONEY(label, "Amount");
  MONEY(symbol, "EUR");
  MONEY(code, "USD");
  MONEY(decimals, 3);
  MONEY(width, CUI_PX(155));
  MONEY(hint, "Before tax");
#define SCRUB(field, v)                                                                \
  CHECK_FACE(cui_scrub_opts, field, v,                                                 \
             cui_scrub(ui, "Width", &value, 0, 100, .field = opts.field))
  SCRUB(format, "%.3f");
  SCRUB(suffix, "px");
  SCRUB(icon, CUI_ICON_PLUS);
  SCRUB(width, CUI_PX(210));
#define EDIT(field, v)                                                                 \
  CHECK_FACE(cui_inline_edit_opts, field, v,                                           \
             cui_inline_edit(ui, "title", empty, sizeof empty, .field = opts.field))
  EDIT(placeholder, "Document title");
  EDIT(size, 24);
  EDIT(font, CUI_FONT_MONO);
  EDIT(width, CUI_PX(45));
#define RECORD(field, v)                                                               \
  CHECK_FACE(cui_shortcut_recorder_opts, field, v,                                     \
             cui_shortcut_recorder(ui, "key", &combo, .field = opts.field))
  RECORD(placeholder, "Press keys");
  RECORD(width, CUI_PX(115));
#define AVATAR(field, v)                                                               \
  CHECK_FACE(cui_avatar_opts, field, v,                                                \
             cui_avatar(ui, "Ada Lovelace", .field = opts.field))
  AVATAR(size, 56);
  AVATAR(status, "online");
  AVATAR(square, true);
  CHECK_FACE(cui_badge_opts, icon, CUI_ICON_PLUS,
             cui_badge(ui, "New", .icon = opts.icon));
  CHECK_FACE(cui_reaction, icon, CUI_ICON_PLUS, cui_reactions(ui, "vote", &opts, 1));
#define LIST(field, v)                                                                 \
  CHECK_FACE(cui_list_item_opts, field, v,                                             \
             cui_list_item(ui, "Release", .field = opts.field))
  LIST(icon, CUI_ICON_CHECK);
  LIST(subtitle, "Public");
  LIST(trailing, "15:30");
  LIST(selected, true);
  LIST(avatar, "Grace Hopper");
  bool open = false;
#define TREE(field, v)                                                                 \
  CHECK_FACE(cui_tree_opts, field, v,                                                  \
             assert(!cui_tree_begin(ui, "Folder", &open, &opts)))
  TREE(icon, CUI_ICON_PLUS);
  TREE(leaf, true);
  TREE(selected, true);
  const char *source = "int main() {\n  return 37;\n}\n";
#define CODE(field, v)                                                                 \
  CHECK_FACE(cui_code_opts, field, v,                                                  \
             cui_code_block(ui, "src", source, .field = opts.field))
  CODE(lang, "c");
  CODE(title, "main.c");
  CODE(line_numbers, true);
  CODE(size, 21);
  CODE(max_height, 40);
  CHECK_FACE(
      cui_code_opts, no_header, true,
      cui_code_block(ui, "src", source, .lang = "c", .no_header = opts.no_header));
  CHECK_FACE(cui_code_opts, highlight_from, 1,
             cui_code_block(ui, "src", source, .highlight_to = 2,
                            .highlight_from = opts.highlight_from));
  CHECK_FACE(cui_code_opts, highlight_to, 2,
             cui_code_block(ui, "src", source, .highlight_from = 1,
                            .highlight_to = opts.highlight_to));
  const char *doc = "{\"items\":[1,2,3],\"active\":true}";
#define JSON_VIEW(field, v)                                                            \
  CHECK_FACE(cui_json_opts, field, v,                                                  \
             cui_json_view(ui, "data", doc, .field = opts.field))
  JSON_VIEW(expand_depth, 1);
  JSON_VIEW(max_nodes, 2);
  JSON_VIEW(plain, true);
  JSON_VIEW(max_height, 50);
  char code[64] = "int n = 3;\n\treturn n;\n";
#define EDITOR(field, v)                                                               \
  CHECK_FACE(cui_code_editor_opts, field, v,                                           \
             cui_code_editor(ui, "edit", code, sizeof code, .field = opts.field))
  EDITOR(width, CUI_PX(190));
  EDITOR(height, 60);
  EDITOR(size, 20);
  EDITOR(tab_size, 8);
  EDITOR(no_line_numbers, true);
  EDITOR(lang, "c");
  CHECK_FACE(cui_code_editor_opts, placeholder, "Type here",
             cui_code_editor(ui, "edit", empty, sizeof empty,
                             .placeholder = opts.placeholder));
  cui_text_mark marks[] = {{1, 6, 2}, {12, 18, 4}};
  CHECK_FACE(cui_code_editor_opts, mark_count, 2,
             cui_code_editor(ui, "edit", code, sizeof code, .marks = marks,
                             .mark_count = opts.mark_count));
  CHECK_FACE(cui_code_editor_opts, marks, marks,
             cui_code_editor(ui, "edit", code, sizeof code, .marks = opts.marks,
                             .mark_count = 2));
  CHECK_FACE(cui_text_mark, start, 3, {
    opts.end = 7;
    cui_code_editor(ui, "edit", code, sizeof code, .marks = &opts, .mark_count = 1);
  });
  CHECK_FACE(
      cui_text_mark, end, 6,
      cui_code_editor(ui, "edit", code, sizeof code, .marks = &opts, .mark_count = 1));
  CHECK_FACE(cui_text_mark, color, 3, {
    opts.end = 7;
    cui_code_editor(ui, "edit", code, sizeof code, .marks = &opts, .mark_count = 1);
  });
  puts("code-faces cui_code_opts cui_code_block cui_code_block_ex cui_json_opts "
       "cui_json_view cui_json_view_ex cui_text_mark cui_code_editor_opts "
       "cui_code_editor cui_code_editor_ex cui_tree_opts cui_tree_begin "
       "cui_list_item_opts cui_list_item cui_list_item_ex");
  assert(value == 37.5f && amount == 1234.567 && !empty[0] && !combo.key);
  puts("control-faces cui_status_button cui_status_button_ex cui_status_button_opts "
       "cui_split_button cui_split_button_ex cui_split_button_opts cui_money_input "
       "cui_money_input_ex cui_money_opts cui_scrub cui_scrub_ex cui_scrub_opts "
       "cui_inline_edit cui_inline_edit_ex cui_inline_edit_opts cui_shortcut_recorder "
       "cui_shortcut_recorder_ex cui_shortcut_recorder_opts cui_avatar cui_avatar_ex "
       "cui_avatar_opts");
  cui_reaction votes[] = {{CUI_ICON_PLUS, 3, false}, {CUI_ICON_X, 7, true}};
  assert(zx_cui_engine_init(&e));
  cui_set_click_on_press(e.ui, false);
  for (int f = 0; f < 5; f++) {
    if (f) {
      point(&e, f % 2 ? CUI_POINTER_DOWN : CUI_POINTER_UP, 16, 14);
    }
    zx_cui_engine_begin(&e, 320, 100, .016f, false);
    int index = cui_reactions(e.ui, "vote", votes, 2);
    assert(index == (f == 2 || f == 4 ? 0 : -1));
    assert(votes[0].active == (f == 2 || f == 3) &&
           votes[0].count == 3 + votes[0].active);
    assert(votes[1].count == 7 && votes[1].active);
    zx_cui_engine_end(&e);
  }
  zx_cui_engine_close(&e);
  puts("reaction-toggle cui_reactions cui_reaction cui_reaction.active "
       "cui_reaction.count");
}
