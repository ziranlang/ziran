#include "engine.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void begin(CuiEngine *e) {
  zx_cui_engine_begin(e, 320, 200, 0.016f, false);
}

/* Test the public key order independently of the implementation's state arrays.
   A held key survives the frame boundary, its shortcut only fires on a press. */
static void shortcuts(CuiEngine *e) {
  static const struct {
    cui_key key;
    const char *name;
  } keys[] = {

#define KEY(k) {CUI_KEY_##k, "CUI_KEY_" #k}
      KEY(TAB),
      KEY(ENTER),
      KEY(ESCAPE),
      KEY(BACKSPACE),
      KEY(DELETE),
      KEY(SPACE),
      KEY(LEFT),
      KEY(RIGHT),
      KEY(UP),
      KEY(DOWN),
      KEY(HOME),
      KEY(END),
      KEY(PAGE_UP),
      KEY(PAGE_DOWN),
      KEY(A),
      KEY(B),
      KEY(C),
      KEY(D),
      KEY(E),
      KEY(F),
      KEY(G),
      KEY(H),
      KEY(I),
      KEY(J),
      KEY(K),
      KEY(L),
      KEY(M),
      KEY(N),
      KEY(O),
      KEY(P),
      KEY(Q),
      KEY(R),
      KEY(S),
      KEY(T),
      KEY(U),
      KEY(V),
      KEY(W),
      KEY(X),
      KEY(Y),
      KEY(Z),
      KEY(0),
      KEY(1),
      KEY(2),
      KEY(3),
      KEY(4),
      KEY(5),
      KEY(6),
      KEY(7),
      KEY(8),
      KEY(9),
      KEY(MINUS),
      KEY(EQUAL),
      KEY(COMMA),
      KEY(PERIOD),
      KEY(SLASH),
      KEY(F1),
      KEY(F2),
      KEY(F3),
      KEY(F4),
      KEY(F5),
      KEY(F6),
      KEY(F7),
      KEY(F8),
      KEY(F9),
      KEY(F10),
      KEY(F11),
      KEY(F12),
      KEY(LEFT_BRACKET),
      KEY(RIGHT_BRACKET),
      KEY(SEMICOLON),
      KEY(APOSTROPHE),
      KEY(BACKSLASH),
      KEY(GRAVE)
#undef KEY
  };
  cui_ctx *ui = e->ui;
  const int mods = CUI_MOD_SUPER | CUI_MOD_SHIFT;
  assert(sizeof keys / sizeof *keys == CUI_KEY_COUNT - 1);
  for (size_t i = 0; i < sizeof keys / sizeof *keys; ++i) {
    cui_key key = keys[i].key;
    assert(key == i + 1);
    cui_input_key(ui, key, true, mods);
    begin(e);
    for (int k = CUI_KEY_NONE; k <= CUI_KEY_COUNT; ++k) {
      assert(cui_key_down(ui, k) == (k == key));
      assert(cui_shortcut(ui, mods, k) == (k == key));
    }
    assert(!cui_shortcut(ui, CUI_MOD_SHIFT, key));
    assert(!cui_shortcut(ui, mods | CUI_MOD_ALT, key));
    zx_cui_engine_end(e);
    begin(e);
    assert(cui_key_action_down(ui, key) && !cui_key_pressed(ui, key));
    zx_cui_engine_end(e);
    cui_input_key(ui, key, true, mods);
    cui_input_key(ui, key, false, 0);
    begin(e);
    assert(!cui_key_down(ui, key) && !cui_key_action_down(ui, key));
    assert(cui_shortcut(ui, mods, key));
    zx_cui_engine_end(e);
    printf("shortcuts cui_mod %s\n", keys[i].name);
  }
  cui_input_key(ui, CUI_KEY_NONE, false, 0);
  assert(!cui_key_mods(ui));
  puts("shortcuts CUI_MOD_SUPER CUI_KEY_COUNT cui_key");
}

static bool touch_hook(cui_ctx *ui, const cui_input_event *event, void *user) {
  (void)ui;
  int *index = user;
  const int fingers[] = {9, 2, 9, 9, 2};
  const int x[] = {11, 31, 14, 14, 39};
  assert(*index < 5 && event->finger == fingers[*index]);
  assert(event->kind == (*index == 2 ? CUI_INPUT_TOUCH_MOVE : CUI_INPUT_TOUCH));
  assert(event->position.x == x[*index] && event->down == (*index < 3));
  (*index)++;
  return false;
}

static void contacts(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  int events = 0;
  cui_set_input_hook(ui, touch_hook, &events);
  assert(CUI_TOUCH_MAX == 10);
  cui_input_touch(ui, CUI_TOUCH_MAX, true, 1, 1);
  cui_input_touch(ui, 9, true, 11, 20);
  cui_input_touch(ui, 2, true, 31, 40);
  cui_input_touch_move(ui, 9, 14, 24);
  begin(e);
  assert(cui_touch_count(ui) == 2 && cui_touch_pressed(ui, 9) &&
         cui_touch_pressed(ui, 2));
  assert(cui_touch_pos(ui, -1).x == 14 && cui_touch_pos(ui, -1).y == 24);
  assert(!cui_mouse_down(ui, CUI_MOUSE_LEFT));
  zx_cui_engine_end(e);
  cui_input_touch_cancel(ui, 9);
  begin(e);
  assert(cui_touch_count(ui) == 1 && !cui_touch_down(ui, 9) &&
         cui_touch_released(ui, 9));
  assert(cui_touch_pos(ui, 9).x == 14 && cui_touch_pos(ui, 9).y == 24);
  assert(cui_touch_down(ui, -1) && !cui_touch_pressed(ui, 2) &&
         cui_touch_pos(ui, -1).x == 31);
  zx_cui_engine_end(e);
  cui_input_touch(ui, 2, false, 39, 48);
  begin(e);
  assert(cui_touch_count(ui) == 0 && cui_touch_released(ui, -1) &&
         !cui_touch_released(ui, 9));
  assert(cui_touch_pos(ui, -1).x == 39 && cui_touch_pos(ui, -1).y == 48 && events == 5);
  cui_set_input_hook(ui, NULL, NULL);
  zx_cui_engine_end(e);
  begin(e);
  assert(!cui_touch_released(ui, -1) && !cui_touch_down(ui, -1));
  zx_cui_engine_end(e);
  puts("contacts CUI_TOUCH_MAX cui_input_touch cui_input_touch_move "
       "cui_input_touch_cancel cui_touch_count cui_touch_down cui_touch_pressed "
       "cui_touch_released cui_touch_pos CUI_INPUT_TOUCH CUI_INPUT_TOUCH_MOVE "
       "cui_input_event.finger");
}

static void files(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  char name[] = "写真/海.jpg";
  const char *paths[] = {name, "música/音.wav"};
  cui_input_file_hover(ui, true, 16, 17);
  begin(e);
  assert(cui_file_drag_active(ui) && cui_dropped_file_count(ui) == 0);
  assert(cui_mouse_pos(ui).x == 16 && cui_mouse_pos(ui).y == 17);
  zx_cui_engine_end(e);
  cui_input_file_drop(ui, paths, 2, 31, 34);
  name[0] = 0;
  begin(e);
  assert(!cui_file_drag_active(ui) && cui_dropped_file_count(ui) == 2);
  assert(!strcmp(cui_dropped_file(ui, 0), "写真/海.jpg") &&
         !strcmp(cui_dropped_file(ui, 1), "música/音.wav"));
  assert(!cui_dropped_file(ui, -1) && !cui_dropped_file(ui, 2));
  zx_cui_engine_end(e);
  begin(e);
  assert(cui_dropped_file_count(ui) == 0 && !cui_dropped_file(ui, 0));
  zx_cui_engine_end(e);
  puts("paths cui_input_file_hover cui_input_file_drop cui_file_drag_active "
       "cui_dropped_file_count cui_dropped_file");
}

static void wheel(cui_ctx *ui, cui_rect rect, void *data) {
  assert(rect.x == 12 && rect.y == 12 && rect.w == 100 && rect.h == 60);
  cui_wheel_region(ui, *(cui_id *)data, rect);
}

static void canvas(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  cui_id region = cui_make_id(ui, "wheel");
  for (int i = 0; i < 5; i++) {
    if (i == 1) {
      zx_cui_engine_pointer(e,
                            &(CuiPointerEvent){CUI_POINTER_WHEEL, true, 20, 30, -1, 2});
    }
    if (i == 2) {
      zx_cui_engine_pointer(
          e, &(CuiPointerEvent){
                 .action = CUI_POINTER_DOWN, .has_position = true, .x = 20, .y = 30});
    }
    if (i == 3) {
      zx_cui_engine_pointer(
          e, &(CuiPointerEvent){
                 .action = CUI_POINTER_UP, .has_position = true, .x = 20, .y = 30});
    }
    if (i == 4) {
      zx_cui_engine_pointer(e, &(CuiPointerEvent){.action = CUI_POINTER_LEAVE});
    }
    begin(e);
    cui_vec2 delta = {5, 6};
    if (i == 1) {
      cui_disabled_scope(ui, true) {
        assert(!cui_wheel_take(ui, region, &delta));
      }
      assert(delta.x == 5 && delta.y == 6);
      assert(cui_wheel_take(ui, region, &delta) && delta.x == -1 && delta.y == 2);
    }
    delta = (cui_vec2){7, 8};
    assert(!cui_wheel_take(ui, region, &delta) && delta.x == 7 && delta.y == 8);
    cui_column(ui, .pad = 12) {
      cui_canvas_result hit =
          cui_canvas(ui, "pad", CUI_PX(100), CUI_PX(60), wheel, &region, sizeof region);
      assert(hit.rect.w == (i ? 100 : 0) && hit.rect.x == (i ? 12 : 0));
      assert(hit.pressed == (i == 2) && hit.clicked == (i == 3));
      if (i >= 1 && i <= 3) {
        assert(hit.hovered && hit.mouse.x == 8 && hit.mouse.y == 18 &&
               cui_wants_mouse(ui));
      }
      if (i == 4) {
        assert(!hit.hovered);
      }
    }
    zx_cui_engine_end(e);
  }
  puts("hit cui_canvas_result cui_canvas_result.rect cui_canvas_result.mouse "
       "cui_canvas_result.hovered "
       "cui_canvas_result.pressed cui_canvas_result.clicked cui_wheel_region "
       "cui_wheel_take cui_wants_mouse cui_disabled_scope cui_column cui_column_begin "
       "cui_box.pad");
}

static cui_id pane(cui_ctx *ui, const char *name, bool component) {
  cui_canvas_ex(ui, name, CUI_PX(80), CUI_PX(30), NULL, NULL, 0,
                &(cui_canvas_opts){.focusable = true, .component_input = component});
  return cui_last_id(ui);
}

static void focus(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  cui_focus_id(ui, 0);
  for (int i = 0; i < 6; i++) {
    if (i >= 1 && i <= 3) {
      int mods = i == 3 ? CUI_MOD_SHIFT : 0;
      cui_input_key(ui, CUI_KEY_TAB, true, mods);
      cui_input_key(ui, CUI_KEY_TAB, false, mods);
    }
    begin(e);
    cui_id a, b;
    pane(ui, "outside", false);
    cui_focus_scope(ui, cui_make_id(ui, "active"), true) {
      a = pane(ui, "first", true);
      cui_focus_scope(ui, cui_make_id(ui, "inactive"), false) {
        pane(ui, "skip", true);
      }
      b = pane(ui, "last", true);
    }
    if (i == 4) {
      cui_request_component_focus(ui, a);
      cui_request_component_focus(ui, b);
    }
    if (i == 5) {
      cui_request_component_focus(ui, cui_make_id(ui, "missing"));
    }
    zx_cui_engine_end(e);
    if (i) {
      cui_id wanted = i == 1 || i == 3 ? a : b;
      assert(cui_focused_id(ui) == wanted && cui_component_has_input(ui, wanted));
      if (i <= 3) {
        assert(cui_focus_visible(ui, wanted));
      }
      cui_input_focus(ui, false);
      assert(!cui_window_focused(ui) && !cui_component_has_input(ui, wanted));
      cui_input_focus(ui, true);
      assert(cui_window_focused(ui) && cui_component_has_input(ui, wanted));
    }
  }
  begin(e);
  zx_cui_engine_end(e);
  assert(!cui_focused_id(ui));
  puts("panes cui_canvas_opts cui_canvas_ex cui_canvas_opts.focusable "
       "cui_canvas_opts.component_input "
       "cui_focus_scope cui_push_focus_scope cui_pop_focus_scope CUI_KEY_TAB "
       "cui_focus_visible cui_request_component_focus cui_component_has_input "
       "cui_window_focused");
}

void interaction(void) {
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  shortcuts(&e);
  contacts(&e);
  files(&e);
  canvas(&e);
  focus(&e);
  zx_cui_engine_close(&e);
}
