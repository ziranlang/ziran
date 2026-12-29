#include "scenes.h"

// Popups, focus and toast timers belong to the whole context. Start every
// comparison from the same closed state and frame time.
static cui_ctx *fresh(void) {
  if (engine.ui) {
    zx_cui_engine_close(&engine);
  }
  engine = (CuiEngine){0};
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  return engine.ui;
}

#define POP(name, x, y, frames, ...)                                                   \
  do {                                                                                 \
    for (int pass = 0; pass < 3; pass++) {                                             \
      cui_ctx *ui = fresh();                                                           \
      bool alt = pass == 1;                                                            \
      for (int f = 0; f < frames; f++) {                                               \
        cui_input_mouse_move(ui, x, y);                                                \
        if ((x) > 0 && (frames) < 50 && (f == 1 || f == 2))                            \
          cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 1);                          \
        begin(1);                                                                      \
        __VA_ARGS__;                                                                   \
        finish();                                                                      \
      }                                                                                \
      check(pass, #name);                                                              \
    }                                                                                  \
  } while (0)

static void menus(void) {
  POP(cui_menu_opts.icon, 0, 300, 3,
      cui_menu(ui, "New", .icon = alt ? CUI_ICON_PLUS : NULL){});
  POP(cui_menu_opts.variant, 0, 300, 3,
      cui_menu(ui, "New", .variant = alt ? CUI_BUTTON_PRIMARY : CUI_BUTTON_GHOST){});
  POP(
      cui_menu_item_opts.font, 15, 15, 5, cui_menu(ui, "New") {
        cui_menu_item(ui, "Variable width",
                      .font = alt ? CUI_FONT_MONO : CUI_FONT_BODY);
      });
  POP(cui_menu_bar_opts.no_border, 0, 300, 3,
      cui_menu_bar(ui, "app", .no_border = alt){cui_menu_bar_menu(ui, "File"){}});
 POP(cui_menu_bar_menu_opts.width,18,15,5,cui_menu_bar(ui,"app"){cui_menu_bar_menu(ui,"File",.width=alt?300:180){cui_menu_item(ui,"New");
}
});
for (int i = 0; i < 3; i++) {
  cui_ctx *ui = fresh();
  bool shown = false;
  for (int f = 0; f < 5; f++) {
    if (f == 2 || f == 3) {
      cui_input_key(ui, CUI_KEY_X, f == 2, CUI_MOD_ALT);
    }
    begin(2);
    cui_menu_bar(ui, "edit") {
      cui_menu_bar_menu(ui, "File", .mnemonic = i == 1 ? 'F' : 'X',
                        .disabled = i == 2) {
        shown = true;
        cui_menu_item(ui, "Cut");
      }
    }
    finish();
  }
  assert(shown == (i == 0));
}
puts("menus cui_menu_bar cui_menu_bar_begin cui_menu_bar_end cui_menu_bar_opts "
     "cui_menu_bar_menu cui_menu_bar_menu_begin cui_menu_bar_menu_end "
     "cui_menu_bar_menu_opts cui_menu_bar_menu_opts.mnemonic "
     "cui_menu_bar_menu_opts.disabled");
#define USER(field, v)                                                                 \
  POP(                                                                                 \
      cui_user_menu_opts.field, 15, 16, 5, cui_user_menu_opts o = {0};                 \
      if (alt) o.field = v;                                                            \
      cui_user_menu(ui, "Ada", .field = o.field) { cui_menu_item(ui, "Edit"); })
USER(detail, "Workspace");
USER(compact, true);
USER(status, "online");
USER(width, 355);
USER(placement, CUI_PLACE_BOTTOM_END);
puts("accounts cui_user_menu cui_user_menu_begin cui_user_menu_end cui_user_menu_opts");
#define QUESTION(field, v)                                                             \
  POP(cui_confirm_popover_opts.field, 20, 15, 5,                                       \
      if (cui_button(ui, "Remove")) cui_popover_open(ui, "ask");                       \
      cui_confirm_popover_opts o = {0}; if (alt) o.field = v;                          \
      cui_confirm_popover(ui, "ask", .field = o.field))
QUESTION(title, "Delete item?");
QUESTION(description, "Remove this file");
QUESTION(confirm_label, "Remove");
QUESTION(cancel_label, "Keep");
QUESTION(danger, true);
QUESTION(placement, CUI_PLACE_RIGHT_START);
puts("confirm cui_confirm_popover cui_confirm_popover_ex cui_confirm_popover_opts");
#define HINT(field, value)                                                             \
  POP(                                                                                 \
      cui_hover_card_opts.field, 0, 12, 42, cui_button(ui, "Open");                    \
      cui_hover_card_opts o = {0}; if (alt) o.field = value;                           \
      cui_hover_card(ui, "help", .field = o.field) { cui_text(ui, "Tip"); })
HINT(delay, 2);
HINT(width, 175);
HINT(placement, CUI_PLACE_RIGHT_START);
puts("preview cui_hover_card cui_hover_card_begin cui_hover_card_end "
     "cui_hover_card_opts");
}

static void tour(void) {
#define STEP(name, ...)                                                                \
  POP(name, 0, 300, 4, cui_button(ui, "Start");                                        \
      cui_tour_step steps[2] = {{.title = "Intro"},                                    \
                                {.target = cui_last_id(ui),                            \
                                 .title = "Learn",                                     \
                                 .body = "Read more"}};                                \
      int i = 1; cui_tour_opts o = {0}; __VA_ARGS__;                                   \
      cui_tour_ex(ui, "tour", steps, 2, &i, &o))
  STEP(cui_tour_step.target, if (alt) steps[1].target = 0);
  STEP(cui_tour_step.placement, if (alt) steps[1].placement = CUI_PLACE_RIGHT_START);
  STEP(cui_tour_step.title, if (alt) steps[1].title = "Select");
  STEP(cui_tour_step.body, if (alt) steps[1].body = "Preview");
  STEP(cui_tour_opts.width, if (alt) o.width = 400);
  STEP(cui_tour_opts.padding, if (alt) o.padding = 23);
  STEP(cui_tour_opts.count_format, if (alt) o.count_format = "Step %d/%d");
  STEP(cui_tour_opts.back_label, if (alt) o.back_label = "Previous");
  STEP(cui_tour_opts.next_label, i = 0; if (alt) o.next_label = "Continue");
  STEP(cui_tour_opts.done_label, if (alt) o.done_label = "Finish");
  const cui_key keys[] = {CUI_KEY_NONE,  CUI_KEY_RIGHT, CUI_KEY_LEFT,
                          CUI_KEY_RIGHT, CUI_KEY_RIGHT, CUI_KEY_ESCAPE};
  const int events[] = {CUI_TOUR_NONE, CUI_TOUR_NEXT, CUI_TOUR_BACK,
                        CUI_TOUR_NEXT, CUI_TOUR_DONE, CUI_TOUR_SKIPPED},
            indices[] = {0, 1, 0, 1, -1, -1};
  cui_ctx *ui = fresh();
  int step = 0;
  cui_tour_step steps[] = {{.title = "Start"}, {.title = "End"}};
  for (int i = 0; i < 6; i++) {
    if (i == 5) {
      step = 0;
    }
    if (i) {
      cui_input_key(ui, keys[i], true, 0);
      cui_input_key(ui, keys[i], false, 0);
    }
    begin(5);
    int e = cui_tour(ui, "show", steps, 2, &step);
    finish();
    assert(e == events[i] && step == indices[i]);
  }
  for (int block = 0; block < 2; block++) {
    ui = fresh();
    step = 0;
    int hits = 0;
    for (int f = 0; f < 6; f++) {
      cui_input_mouse_move(ui, 16, 14);
      if (f == 3 || f == 4) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 3);
      }
      begin(5);
      hits += cui_button(ui, "Start");
      steps[0].target = cui_last_id(ui);
      cui_tour(ui, "target", steps, 2, &step, .block_target = block);
      finish();
    }
    assert(hits == !block);
  }
  puts("guide cui_tour cui_tour_ex cui_tour_opts cui_tour_opts.block_target "
       "cui_tour_step CUI_TOUR_NONE CUI_TOUR_NEXT CUI_TOUR_BACK CUI_TOUR_DONE "
       "CUI_TOUR_SKIPPED");
}

static void messages(void) {
#define TOAST(field, v)                                                                \
  POP(                                                                                 \
      cui_toast_opts.field, 0, 0, 6, if (!f) {                                         \
        cui_toast_opts o = {0};                                                        \
        if (alt)                                                                       \
          o.field = v;                                                                 \
        cui_toast_ex(ui, "Saved", &o);                                                 \
      })
  TOAST(description, "Done");
  TOAST(action, "Undo");
  TOAST(tone, CUI_TONE_DANGER);
  TOAST(show_timer, true);
  TOAST(duration, .02f);
  for (int click = 0; click < 2; click++) {
    cui_ctx *ui = fresh();
    int handle = 0;
    begin(9);
    finish();
    memcpy(reference, surface, sizeof surface);
    for (int f = 0; f < 9; f++) {
      if (f == 4 || f == 5) {
        cui_input_mouse_move(ui, 724, 314);
        if (click) {
          cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 4);
        }
      }
      begin(9);
      if (!f) {
        handle = cui_toast(ui, "Deleted", .action = "Undo", .duration = -1);
      }
      if (f == 5 && !click) {
        cui_toast_dismiss(ui, handle);
      }
      finish();
      assert(cui_toast_action_clicked(ui, handle) == (click && f == 5));
      assert(!cui_toast_action_clicked(ui, handle));
      if (f == 3) {
        assert(memcmp(reference, surface, sizeof surface));
      }
    }
    assert(!memcmp(reference, surface, sizeof surface));
  }
  puts("messages cui_toast cui_toast_ex cui_toast_opts cui_toast_dismiss "
       "cui_toast_action_clicked");
}

static void select_actions(void) {
  cui_selection_action a = {CUI_ICON_PLUS, "Add", CUI_TONE_DANGER};
#define BULK(field, value)                                                             \
  POP(cui_selection_action.field, 0, 310, 4, cui_button(ui, "Preview");                \
      cui_selection_action choice = a; if (alt) choice.field = value;                  \
      cui_selection_bar(ui, "bulk", 1, &choice, 1))
  BULK(icon, CUI_ICON_TRASH_2);
  BULK(label, "Delete records");
  BULK(tone, 0);
  POP(cui_selection_bar_opts.count_format, 0, 310, 4, cui_button(ui, "Preview");
      cui_selection_bar(ui, "bulk", 2, &a, 1,
                        .count_format = alt ? "Picked %d" : NULL));
  POP(cui_selection_bar_opts.anchor, 0, 310, 4, cui_button(ui, "First");
      cui_id id = cui_last_id(ui); cui_button(ui, "Second");
      cui_selection_bar(ui, "bulk", 1, &a, 1, .anchor = alt ? id : 0));
  for (int keep = 0; keep < 2; keep++) {
    cui_ctx *ui = fresh();
    bool flags[] = {true, true, true};
    for (int f = 0; f < 4; f++) {
      if (f == 3) {
        cui_input_key(ui, CUI_KEY_ESCAPE, true, 0);
      }
      begin(1);
      cui_button(ui, "Preview");
      int result = cui_selection_bar(ui, "bulk", 0, &a, 1, .selected = flags,
                                     .item_count = 2, .no_escape = keep);
      finish();
      bool cleared = f == 3 && !keep;
      assert(result == (cleared ? CUI_SELECTION_CLEARED : CUI_SELECTION_NONE));
      assert(flags[0] == !cleared && flags[1] == !cleared && flags[2]);
    }
  }
  puts("selection cui_selection_action cui_selection_bar cui_selection_bar_ex "
       "cui_selection_bar_opts cui_selection_bar_opts.selected "
       "cui_selection_bar_opts.item_count cui_selection_bar_opts.no_escape "
       "CUI_SELECTION_CLEARED CUI_SELECTION_NONE");
  POP(cui_selection_ring_opts.name, 0, 310, 4, cui_button(ui, "First");
      cui_button(ui, "Target");
      cui_selection_ring(ui, CUI_RGB(0xee0088), .name = alt ? "Kate" : NULL));
  POP(cui_selection_ring_opts.radius, 0, 310, 4, cui_button(ui, "First");
      cui_button(ui, "Target");
      cui_selection_ring(ui, CUI_RGB(0xee0088), .radius = alt ? 16 : 1));
  puts("selection-ring cui_selection_ring cui_selection_ring_ex "
       "cui_selection_ring_opts");
}

static void more_prompts(void) {
  cui_speed_action action = {CUI_ICON_TRASH_2, "Delete"};
  POP(cui_speed_dial_opts.icon, 0, 310, 3,
      cui_speed_dial(ui, "dial", &action, 1,
                     .icon = alt ? CUI_ICON_TRASH_2 : CUI_ICON_PLUS));
  POP(cui_speed_action.icon, 20, 20, 6, cui_speed_action item = action;
      if (alt) item.icon = CUI_ICON_PLUS;
      cui_speed_dial(ui, "dial", &item, 1, .placement = CUI_PLACE_BOTTOM_START));
  POP(cui_speed_action.label, 20, 20, 6, cui_speed_action item = action;
      if (alt) item.label = "Discard all";
      cui_speed_dial(ui, "dial", &item, 1, .placement = CUI_PLACE_BOTTOM_START));
  POP(cui_speed_dial_opts.placement, 20, 20, 6,
      cui_speed_dial(ui, "dial", &action, 1,
                     .placement = alt ? CUI_PLACE_RIGHT : CUI_PLACE_BOTTOM_START));
  POP(cui_speed_dial_opts.tooltip, 20, 20, 56,
      cui_speed_dial(ui, "dial", &action, 1, .tooltip = alt ? "Options" : NULL));
  puts("dial cui_speed_dial cui_speed_dial_ex cui_speed_dial_opts cui_speed_action");
  POP(cui_dialog_opts.description, 0, 300, 5, bool open = true; cui_dialog(
          ui, "Settings", &open, .description = alt ? "Change preferences" : NULL){});
  POP(cui_dialog_opts.no_close_button, 0, 300, 5, bool open = true;
      cui_dialog(ui, "Settings", &open, .no_close_button = alt){});
  POP(cui_sheet_opts.description, 0, 300, 5, bool open = true; cui_sheet(
          ui, "Settings", &open, .description = alt ? "Change preferences" : NULL){});
  POP(cui_confirm_opts.icon, 0, 300, 4,
      cui_confirm_button(ui, "Remove", .icon = alt ? CUI_ICON_TRASH_2 : NULL));
}

static void dialog_motion(bool resize) {
  for (int pass = 0; pass < 3; pass++) {
    cui_ctx *ui = fresh();
    bool open = true;
    for (int f = 0; f < 10; f++) {
      cui_input_mouse_move(ui, (resize ? 570 : 400) + (f >= 6 ? 60 : 0),
                           resize ? 180 : 155);
      if (f == 5 || f == 7) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 5);
      }
      begin(1);
      cui_dialog(ui, "Settings", &open, .width = 320, .persistent = true,
                 .draggable = !resize && pass == 1, .resizable = resize && pass == 1) {
        cui_button(ui, "Apply");
      }
      finish();
      assert(open);
    }
    check(pass, resize ? "cui_dialog_opts.resizable" : "cui_dialog_opts.draggable");
  }
}

static void overflow(void) {
  const char *icons[] = {CUI_ICON_PLUS, CUI_ICON_TRASH_2, CUI_ICON_PLUS,
                         CUI_ICON_TRASH_2};
  const char *labels[] = {"Add", "Remove", "More", "Delete"};
  cui_model models[] = {{"Quick", "Local"}, {"Detailed", "Remote"}};
  POP(cui_model_picker_opts.placement, 20, 15, 6, int value = 0;
      cui_model_picker(ui, "models", models, 2, &value,
                       .placement = alt ? CUI_PLACE_RIGHT : CUI_PLACE_BOTTOM_START));
  POP(cui_split_button_opts.item_icons, 72, 14, 6,
      cui_split_button(ui, "Save", labels, 2, .item_icons = alt ? icons : NULL));
  // A narrow toolbar moves the radio group into More after measuring it.
  for (int pass = 0; pass < 3; pass++) {
    cui_ctx *ui = fresh();
    int index = 0;
    for (int f = 0; f < 8; f++) {
      cui_input_mouse_move(ui, 20, 16);
      if (f == 3 || f == 4) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 3);
      }
      begin(1);
      cui_column(ui, .width = CUI_PX(95)) {
        cui_toolbar(ui, "edit", .style = CUI_TOOLBAR_PLAIN) {
          cui_toolbar_radio(ui, "group", icons, 4, &index,
                            .labels = pass == 1 ? labels : NULL);
        }
      }
      finish();
    }
    check(pass, "cui_toolbar_radio_opts.labels");
  }
}

void prompts_ui(void) {
  overflow();
  dialog_motion(false);
  dialog_motion(true);
  select_actions();
  more_prompts();
  menus();
  tour();
  messages();
  zx_cui_engine_close(&engine);
}
