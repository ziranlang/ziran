#include "scenes.h"

static void drag(cui_ctx *ui, int f, int x, int y, int dx, int dy) {
  cui_input_mouse_move(ui, x + (f >= 2 ? dx : 0), y + (f >= 2 ? dy : 0));
  if (f == 1 || f == 4) {
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 1);
  }
}

static void lists(cui_ctx *ui) {
  int order[] = {9, 7, 8};
  for (int f = 0; f < 5; f++) {
    drag(ui, f, 18, 16, 0, 122);
    begin(1000);
    cui_reorder_begin(ui, "list", order, 3);
    for (int k = 0; k < 3; k++) {
      cui_reorder_item(ui, k) {
        cui_textf(ui, "Item %d", order[k]);
      }
    }
    assert(cui_reorder_end(ui) == (f == 4));
    finish();
  }
  assert(order[0] == 7 && order[1] == 8 && order[2] == 9);
  puts("sort cui_reorder_begin cui_reorder_item cui_reorder_item_begin "
       "cui_reorder_item_end cui_reorder_end");
#define COLUMN(field, v)                                                               \
  SHOW(cui_kanban_column_opts.field, cui_kanban_column_opts o = {0};                   \
       if (alt) o.field = v; cui_kanban_begin(ui, "board");                            \
       cui_kanban_column_begin_ex(ui, "Review", 2, &o); cui_kanban_column_end(ui);     \
       cui_kanban_end(ui, NULL))
  COLUMN(width, 410);
  COLUMN(dot, CUI_RGB(0xe53751));
  COLUMN(limit, 1);
  for (int bottom = 0; bottom < 2; bottom++) {
    for (int f = 0; f < 5; f++) {
      drag(ui, f, 45, 70, 290, bottom ? 88 : -35);
      begin(1010 + bottom);
      cui_kanban_begin(ui, "board");
      for (int i = 0; i < 2; i++) {
        cui_kanban_column_begin(ui, i ? "Next" : "First", 1);
        cui_kanban_card_begin(ui, 52 + i);
        cui_text(ui, "Job");
        cui_kanban_card_end(ui);
        cui_kanban_column_end(ui);
      }
      cui_kanban_move move = {0};
      bool dropped = cui_kanban_end(ui, &move);
      finish();
      assert(dropped == (f == 4));
      if (dropped) {
        assert(move.card == 52 && !move.from_column && move.to_column == 1 &&
               move.to_index == bottom);
      }
    }
  }
  puts(
      "boards cui_kanban_begin cui_kanban_end cui_kanban_column_begin "
      "cui_kanban_column_begin_ex cui_kanban_column_end cui_kanban_column_opts "
      "cui_kanban_card_begin cui_kanban_card_end cui_kanban_move cui_kanban_move.card "
      "cui_kanban_move.from_column cui_kanban_move.to_column cui_kanban_move.to_index");
}

static int swipe(cui_ctx *ui, cui_swipe_action action) {
  cui_swipe_item_begin(ui, "slide", &action, 1, &action, 1);
  cui_box(ui, .height = CUI_PX(80), .width = CUI_FILL) {
    cui_text(ui, "Message");
  }
  return cui_swipe_item_end(ui);
}

static void swipes(cui_ctx *ui) {
  cui_swipe_action base = {CUI_ICON_PLUS, "Add", CUI_TONE_SUCCESS};
#define SLIDE(field, v)                                                                \
  do {                                                                                 \
    for (int pass = 0; pass < 3; pass++) {                                             \
      cui_swipe_action item = base;                                                    \
      if (pass == 1)                                                                   \
        item.field = v;                                                                \
      for (int f = 0; f < 5; f++) {                                                    \
        drag(ui, f, 100, 26, 80, 0);                                                   \
        begin(__LINE__ * 4 + pass);                                                    \
        assert(swipe(ui, item) == -1);                                                 \
        finish();                                                                      \
      }                                                                                \
      check(pass, "cui_swipe_action." #field);                                         \
    }                                                                                  \
  } while (0)
  SLIDE(label, "New");
  SLIDE(icon, CUI_ICON_CHECK);
  SLIDE(tone, CUI_TONE_DANGER);
  for (int i = 0; i < 2; i++) {
    for (int f = 0; f < 5; f++) {
      drag(ui, f, i ? 750 : 35, 26, i ? -680 : 680, 0);
      begin(1030 + i);
      int result = swipe(ui, base);
      finish();
      assert(result == (f < 4 ? -1 : i * 100));
    }
  }
  puts("swipe cui_swipe_action cui_swipe_item_begin cui_swipe_item_end");
}

static void effects(cui_ctx *ui) {
  cui_input_mouse_move(ui, 32, 34);
#define SPOT(field, v)                                                                 \
  SHOW(                                                                                \
      cui_spotlight_opts.field, cui_spotlight_opts o = {0}; if (alt) o.field = v;      \
      cui_spotlight(ui, "card", .field = o.field) {                                    \
        cui_text(ui, "Title");                                                         \
        cui_text(ui, "Body");                                                          \
      })
  SPOT(width, CUI_PX(270));
  SPOT(height, CUI_PX(230));
  SPOT(color, CUI_RGB(0xff0055));
  SPOT(pad, 42);
  SPOT(gap, 40);
  cui_input_mouse_move(ui, 715, 290);
  cui_set_reduced_motion(ui, false);
  for (int beam = 0; beam < 2; beam++) {
    for (int f = 0; f < 10; f++) {
      begin(1040 + beam);
      cui_spotlight(ui, "light", .beam = beam, .width = CUI_PX(300)) {
        cui_text(ui, "Static");
      }
      finish();
      if (f == 2) {
        memcpy(reference, surface, sizeof surface);
      }
    }
    assert((memcmp(reference, surface, sizeof surface) != 0) == beam);
  }
  cui_set_reduced_motion(ui, true);
#define COVER(field, v) SHOW(cui_veil_opts.field,bool visible=false;cui_veil_opts o={0};if(alt)o.field=v;cui_veil(ui,"cover",&visible,.field=o.field){cui_box(ui,.width=CUI_PX(320),.height=CUI_PX(140)){cui_text(ui,"Detail"); \
  }                                                                                                                                                                                                                            \
  })
  COVER(label, "Private");
  COVER(hint, "Click to read");
  COVER(radius, 26);
  COVER(color, CUI_RGB(0x40bbff));
  COVER(width, CUI_PX(420));
  for (int i = 0; i < 2; i++) {
    bool shown = false;
    for (int f = 0; f <= 4; f++) {
      cui_input_mouse_move(ui, 40, 25);
      if (f) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f % 2);
      }
      begin(1050 + i);
      cui_veil(ui, "card", &shown, .toggle = i) {
        cui_box(ui, .width = CUI_PX(320), .height = CUI_PX(140)) {
          cui_text(ui, "Read");
        }
      }
      finish();
      if (f == 2) {
        assert(shown);
      }
    }
    assert(shown == !i);
  }
  puts("cover cui_veil cui_veil_begin_ex cui_veil_end cui_veil_opts "
       "cui_veil_opts.toggle cui_spotlight cui_spotlight_begin cui_spotlight_end "
       "cui_spotlight_opts cui_spotlight_opts.beam");
}

static void strokes(cui_ctx *ui) {
  for (int pass = 0; pass < 3; pass++) {
    for (int f = 0; f < 10; f++) {
      drag(ui, f % 5, 30, f < 5 ? 30 : 80, 115, 25);
      begin(1080 + pass);
      cui_signature_pad(ui, "ink",
                        .ink = pass == 1 ? CUI_RGB(0x11ee77) : CUI_RGB(0xf01010));
      finish();
    }
    check(pass, "cui_signature_opts.ink");
    begin(1080 + pass);
    const cui_vec2 *points;
    const int *ends;
    int count = 0;
    int n = cui_signature_points(ui, "ink", &points, &ends, &count);
    assert(n == 4 && count == 2 && ends[0] == 2 && ends[1] == 4 &&
           points[1].x - points[0].x == 115 && points[2].y - points[0].y == 50);
    cui_signature_clear(ui, "ink");
    assert(cui_signature_points(ui, "ink", NULL, NULL, &count) == 0 && !count);
    finish();
  }
  puts("signature cui_signature_points cui_signature_clear");
}

void drag_input(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  lists(engine.ui);
  swipes(engine.ui);
  effects(engine.ui);
  strokes(engine.ui);
  zx_cui_engine_close(&engine);
}
