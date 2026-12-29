#include "engine.h"
#include "selection.h"
#include <assert.h>
#include <stdio.h>

/* Expectations are literal event transitions and a pixel grid derived from
   the public CUI contract. No reference rendering or captured snapshots. */
static void paint(cui_ctx *ui, cui_rect box, void *user) {
  assert(box.x == 0 && box.y == 0 && box.w == 64 && box.h == 32);
  cui_draw_rect(ui, box, CUI_CORNERS(0), CUI_RGB(0x123456));
  cui_push_clip(ui, (cui_rect){5, 3, 12, 7});
  cui_draw_rect(ui, box, CUI_CORNERS(0), *(cui_color *)user);
  cui_pop_clip(ui);
  cui_draw_rect(ui, (cui_rect){40, 20, 4, 6}, CUI_CORNERS(0), CUI_RGB(0xaabbcc));
}

static void pixels(CuiEngine *e) {
  unsigned char image[32][64 * 4 + 8];
  memset(image, 0xed, sizeof image);
  cui_ctx *ui = e->ui;
  for (int i = 0; i < 3; i++) {
    zx_cui_engine_begin(e, 64, 32, 0.03125f, i == 2);
    assert(cui_frame_count(ui) == (unsigned)i + 1);
    assert(cui_time(ui) == (i + 1) / 32.0 && cui_delta_time(ui) == 0.03125f);
    assert(cui_get_theme_mode(ui) == (i == 2 ? CUI_THEME_DARK : CUI_THEME_LIGHT));
    cui_vec2 size = cui_viewport_size(ui);
    assert(size.x == 64 && size.y == 32);
    cui_color color = i == 2 ? CUI_RGBA(0x872143ff) : CUI_RGBA(0xabcdefff);
    cui_canvas(ui, "grid", CUI_PX(64), CUI_PX(32), paint, &color, sizeof color);
    color = CUI_TRANSPARENT; /* the deferred callback must have its own copy */
    zx_cui_engine_end(e);
    const cui_draw_data *data = cui_get_draw_data(ui);
    assert(data->width_px == 64 && data->height_px == 32);
    assert(data->command_count > 0 && data->index_count > 0 &&
           data->index_count % 3 == 0);
    for (int j = 0; j < data->index_count; j++) {
      assert(data->indices[j] < (unsigned)data->vertex_count);
    }
    assert(zx_cui_engine_render(e, image, 64, 32, sizeof image[0]) == (i != 1));
    int x0, y0, w, h;
    assert(cui_sw_last_damage(e->renderer, &x0, &y0, &w, &h) == (i != 1));
    if (i != 1) {
      assert(x0 <= 5 && y0 <= 3 && x0 + w >= 17 && y0 + h >= 10);
    }
    for (int y = 0; y < 32; y++) {
      for (int x = 0; x < 64; x++) {
        const char *rgb = "\x12\x34\x56\xff";
        if (x >= 5 && x < 17 && y >= 3 && y < 10) {
          rgb = i == 2 ? "\x87\x21\x43\xff" : "\xab\xcd\xef\xff";
        }
        if (x >= 40 && x < 44 && y >= 20 && y < 26) {
          rgb = "\xaa\xbb\xcc\xff";
        }
        assert(!memcmp(image[y] + 4 * x, rgb, 4));
      }
      for (int j = 256; j < 264; j++) {
        assert(image[y][j] == 0xed);
      }
    }
  }
  puts(
      "grid cui_paint_fn cui_canvas CUI_PX cui_rect.x cui_rect.y cui_rect.w cui_rect.h "
      "cui_draw_rect cui_push_clip cui_pop_clip CUI_RGB CUI_RGBA cui_sw_render "
      "CUI_SW_RGBA cui_sw_last_damage cui_sw_set_incremental cui_get_draw_data "
      "cui_draw_data.width_px cui_draw_data.height_px cui_draw_data.command_count "
      "cui_draw_data.index_count cui_draw_data.indices cui_draw_data.vertex_count");
  puts("frames cui_vec2 cui_set_viewport cui_viewport_size cui_vec2.x cui_vec2.y "
       "cui_set_theme "
       "cui_get_theme_mode CUI_THEME_LIGHT CUI_THEME_DARK cui_begin_frame "
       "cui_end_frame cui_frame_count cui_time cui_delta_time");
}

static cui_input_event events[8];
static int count;

static bool record(cui_ctx *ui, const cui_input_event *event, void *user) {
  assert(ui == user && count < 8);
  events[count++] = *event;
  return false;
}

static void pointer(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  cui_set_input_hook(ui, record, ui);
  zx_cui_engine_pointer(e, &(CuiPointerEvent){CUI_POINTER_WHEEL, true, 23, 11, -2, 3});
  assert(count == 2 && events[0].kind == CUI_INPUT_MOUSE_MOVE &&
         events[0].position.x == 23 && events[0].position.y == 11);
  assert(events[1].kind == CUI_INPUT_SCROLL && events[1].delta.x == -2 &&
         events[1].delta.y == 3);
  zx_cui_engine_pointer(e, &(CuiPointerEvent){.action = CUI_POINTER_DOWN});
  zx_cui_engine_pointer(e, &(CuiPointerEvent){.action = CUI_POINTER_UP});
  assert(count == 3 && events[2].kind == CUI_INPUT_MOUSE_BUTTON &&
         events[2].button == CUI_MOUSE_LEFT && events[2].down);
  zx_cui_engine_begin(e, 320, 160, 0.016f, false);
  assert(cui_mouse_pos(ui).x == 23 && cui_mouse_pos(ui).y == 11);
  assert(cui_mouse_down(ui, CUI_MOUSE_LEFT) && cui_mouse_clicked(ui, CUI_MOUSE_LEFT));
  zx_cui_engine_end(e);
  assert(count == 4 && !events[3].down && events[3].kind == CUI_INPUT_MOUSE_BUTTON);
  zx_cui_engine_pointer(e, &(CuiPointerEvent){.action = CUI_POINTER_LEAVE});
  assert(count == 5 && events[4].kind == CUI_INPUT_MOUSE_LEAVE);
  cui_set_input_hook(ui, NULL, NULL);
  zx_cui_engine_begin(e, 320, 160, 0.016f, false);
  assert(!cui_mouse_down(ui, CUI_MOUSE_LEFT) && !cui_mouse_clicked(ui, CUI_MOUSE_LEFT));
  zx_cui_engine_end(e);
  puts("tap cui_input_hook_fn cui_input_event cui_input_event_kind cui_mouse_button "
       "cui_set_input_hook cui_input_mouse_move cui_input_mouse_button "
       "cui_input_mouse_leave cui_input_scroll cui_mouse_pos cui_mouse_down "
       "cui_mouse_clicked CUI_MOUSE_LEFT CUI_INPUT_MOUSE_MOVE CUI_INPUT_SCROLL "
       "CUI_INPUT_MOUSE_BUTTON CUI_INPUT_MOUSE_LEAVE cui_input_event.kind "
       "cui_input_event.position cui_input_event.delta cui_input_event.button "
       "cui_input_event.down");
}

static void slider(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  const cui_key keys[] = {CUI_KEY_NONE,  CUI_KEY_RIGHT, CUI_KEY_UP,
                          CUI_KEY_DOWN,  CUI_KEY_LEFT,  CUI_KEY_END,
                          CUI_KEY_RIGHT, CUI_KEY_HOME,  CUI_KEY_DOWN};
  const float expected[] = {40, 42, 62, 60, 58, 100, 100, 0, 0};
  float value = 40;
  cui_id track = 0;
  for (int i = 0; i < 9; i++) {
    int mods = i == 2 ? CUI_MOD_SHIFT : 0;
    if (i) {
      cui_focus_id(ui, track);
      cui_input_key(ui, keys[i], true, mods);
      assert(cui_key_down(ui, keys[i]) && cui_key_action_down(ui, keys[i]));
      cui_input_key(ui, keys[i], false, mods);
    }
    zx_cui_engine_begin(e, 320, 160, 0.016f, false);
    if (i) {
      assert(cui_key_pressed(ui, keys[i]) && !cui_key_down(ui, keys[i]) &&
             cui_key_mods(ui) == mods);
    }
    float old = value;
    bool changed = cui_slider_ex(ui, "Volume", &value, 0, 100,
                                 &(cui_slider_opts){.step = 2, .width = CUI_PX(200)});
    if (i) {
      assert(cui_focused_id(ui) == track);
    }
    assert(value == expected[i] && changed == (old != expected[i]));
    if (i) {
      assert(cui_last_id(ui) == track && cui_last_rect(ui).w == 200);
    }
    track = cui_last_id(ui);
    zx_cui_engine_end(e);
    assert(track && cui_get_rect(ui, track).w == 200);
  }
  puts("steps cui_slider_opts cui_slider_ex cui_slider_opts.step cui_slider_opts.width "
       "cui_last_id "
       "cui_last_rect cui_get_rect cui_focus_id cui_focused_id cui_input_key "
       "cui_key_down cui_key_action_down cui_key_pressed cui_key_mods CUI_MOD_SHIFT "
       "CUI_KEY_RIGHT CUI_KEY_LEFT CUI_KEY_UP CUI_KEY_DOWN CUI_KEY_HOME CUI_KEY_END");
}

/* Each control is alone at the origin. A normal click activates on release,
   a press override fires once on down, and disabled controls ignore both. */
static void controls(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  cui_set_click_on_press(ui, false);
  for (int kind = 0; kind < 4; kind++) {
    bool on = false;
    int choice = 0;
    for (int i = 0; i < 9; i++) {
      bool press = i == 3 || i == 4;
      bool disabled = i >= 5;
      if (i) {
        zx_cui_engine_pointer(
            e, &(CuiPointerEvent){.action = i % 2 ? CUI_POINTER_DOWN : CUI_POINTER_UP,
                                  .has_position = true,
                                  .x = 8,
                                  .y = 10});
      }
      zx_cui_engine_begin(e, 320, 160, 0.016f, false);
      cui_push_click_on_press(ui, press);
      assert(cui_is_click_on_press(ui) == press);
      cui_push_disabled(ui, i == 5 || i == 6);
      cui_push_disabled(ui, false);
      assert(cui_is_disabled(ui) == (i == 5 || i == 6));
      bool changed;
      switch (kind) {
      case 0:
        changed = cui_button(ui, "Save", .loading = i >= 7);
        break;
      case 1:
        changed = cui_checkbox(ui, "Print", &on, .disabled = i >= 7);
        break;
      case 2:
        changed = cui_switch(ui, "Alerts", &on, .disabled = i >= 7);
        break;
      default:
        changed = cui_radio(ui, "Scale", &choice, disabled ? 9 : 7, .disabled = i >= 7);
        break;
      }
      assert(changed == (i == 2 || (i == 3 && kind != 3)));
      if (kind == 1 || kind == 2) {
        assert(on == (i == 2));
      }
      if (kind == 3) {
        assert(choice == (i < 2 ? 0 : 7));
      }
      cui_pop_disabled(ui);
      cui_pop_disabled(ui);
      cui_pop_click_on_press(ui);
      assert(!cui_is_disabled(ui) && !cui_is_click_on_press(ui));
      zx_cui_engine_end(e);
    }
  }
  puts("controls cui_check_opts cui_button cui_button_ex cui_button_opts.loading "
       "cui_checkbox "
       "cui_checkbox_ex cui_switch cui_switch_ex cui_radio cui_radio_ex "
       "cui_check_opts.disabled cui_push_disabled cui_pop_disabled cui_is_disabled "
       "cui_push_click_on_press cui_pop_click_on_press cui_is_click_on_press");
}

void editing(void);
void interaction(void);
void layout(void);
void containers(void);
void lifecycle(void);
void palette(void);
void actions(void);
void widgets(void);
void overlays(void);
void drawing(void);
void icon_sheet(void);
void calendar(void);
void pickers(void);
void renderer(void);
void voice(void);
void typography(void);
void tools(void);
void panels(void);
void planning(void);
void timeline(void);
void structures(void);
void monitoring(void);
void photograph(void);
void diagrammer(void);
void workspaces(void);
void formfields(void);
void appearance(void);
void filesystem(void);
void navigation(void);
void prompts_ui(void);
void drag_input(void);
void multimedia(void);
void dev_clicks(void);
void profile_ui(void);
void dial_input(void);
void chart_keys(void);
void grid_input(void);


int main(void) {
  tools();
  panels();
  planning();
  timeline();
  structures();
  monitoring();
  photograph();
  diagrammer();
  workspaces();
  formfields();
  appearance();
  filesystem();
  navigation();
  prompts_ui();
  drag_input();
  multimedia();
  dev_clicks();
  profile_ui();
  dial_input();
  chart_keys();
  grid_input();
  drawing();
  renderer();
  voice();
  typography();
  icon_sheet();
  calendar();
  pickers();
  overlays();
  widgets();
  actions();
  lifecycle();
  palette();
  editing();
  interaction();
  layout();
  containers();
  const char *mixed = "12345678é界😀z";
  const int offsets[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 13, 17, 17, 18, 18};
  for (int i = 0; i < 15; i++) {
    assert(zx_cui_byte_offset(mixed, 18, i) == offsets[i]);
  }
  CuiEngine engine = {0};
  assert(zx_cui_engine_init(&engine));
  pixels(&engine);
  pointer(&engine);
  slider(&engine);
  controls(&engine);
  zx_cui_engine_close(&engine);
}
