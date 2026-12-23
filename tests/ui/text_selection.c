#include "../../src/platform/image.h"
#include "../../src/zx/ui/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

// Exercise native rendering, layout and text metrics without opening a window.
int __wrap_platform_open(const App *scene) {
  return scene != NULL;
}

int __wrap_platform_apply(const App *scene) {
  assert(scene);
  return 0;
}

void __wrap_platform_redraw(const App *scene) {
  assert(scene);
}

void __wrap_platform_close(void) {
}

static void verify(const char *field, const char *text, int start, int end) {
  assert(!strcmp(zx_ui_focused_input(), field));
  Node *node = zx_ui_input_node();
  assert(node);
  const char *live = zx_ui_pending_text();
  assert(!strcmp(live ? live : zx_ui_node_string(node, SEM_VALUE), text));
  AppEditor *view = &zx_ui.bundle->scene.editor;
  assert(view->visible && !strcmp(view->text, text));
  assert(view->cursor == text_input_byte(text, end));
  assert(view->anchor == text_input_byte(text, start));
  int token, anchor, caret;
  zx_ui_input_selection_request(&token, &anchor, &caret);
  assert(anchor == start && caret == end);
}

static void expect_text(const char *id, const char *text) {
  int i = ui_node_find(zx_ui.bundle, id);
  assert(i >= 0);
  const char *v = zx_ui.bundle->node[i].text;
  assert(v && !strcmp(v, text));
}

static void focus_field(const char *id) {
  int index = ui_node_find(zx_ui.bundle, id);
  assert(index >= 0);
  ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, index, 1);
  zx_ui_input_focus(index);
  zx_ui_update();
}

static void check_edits(ZxRuntime *r) {
  const char *draft = "a🙂中\né";
  unsigned long before = zx_ui_update_count();
  zx_ui_text_selection(zx_utf8(r, draft), 3, 7);
  verify("draft", draft, 3, 7);
  assert(zx_ui_pending_text());
  double deadline = zx_ui.editor_refresh_at;
  zx_ui_selection(3, 7);
  verify("draft", draft, 3, 7);
  zx_ui_selection(4, 1);
  verify("draft", draft, 1, 4);
  zx_ui_selection(-1, 1);
  verify("draft", draft, 1, 4);
  zx_ui_selection(2, 50);
  verify("draft", draft, 1, 7);
  assert(zx_ui.editor_refresh_at == deadline && zx_ui_update_count() == before);
  focus_field("observed");
  assert(!zx_ui_pending_text());
  expect_text("saved", draft);
  expect_text("events", "s0,0");
  zx_ui_text_selection(zx_utf8(r, "a🙂b"), 3, 1);
  verify("observed", "a🙂b", 1, 3);
  expect_text("events", "s0,0is1,3");
  before = zx_ui_update_count();
  zx_ui_selection(1, 3);
  assert(zx_ui_update_count() == before);
  zx_ui_selection(0, 4);
  expect_text("events", "s0,0is1,3s0,4");
  zx_ui_text_selection(zx_utf8(r, "rewrite"), 7, 7);
  verify("observed", "OK", 2, 2);
  expect_text("events", "s0,0is1,3s0,4is7,7");
  zx_ui_text_selection(zx_utf8(r, "reject"), 6, 6);
  verify("observed", "OK", 2, 2);
  expect_text("events", "s0,0is1,3s0,4is7,7is6,6");
  zx_ui_text_selection(zx_utf8(r, "focus"), 5, 5);
  verify("draft", draft, 3, 3);
  expect_text("events", "s0,0is1,3s0,4is7,7is6,6ib");
  assert(!zx_ui_pending_text());
  zx_ui_text_selection(zx_utf8(r, "last🙂"), 6, 6);
  zx_ui_selection(4, 6);
  verify("draft", "last🙂", 4, 6);
  zx_ui_input_focus(-1);
  zx_ui_update();
  expect_text("saved", "last🙂");
}

static void check_password(ZxRuntime *r) {
  focus_field("password");
  zx_ui_text_selection(zx_utf8(r, "a🙂三"), 4, 4);
  assert(!zx_ui_pending_text());
  assert(!strcmp(zx_ui_node_string(zx_ui_input_node(), SEM_VALUE), "a🙂三"));
  AppEditor *view = &zx_ui.bundle->scene.editor;
  assert(view->visible && !strcmp(view->text, "•••"));
  assert(view->anchor == 9 && view->cursor == 9);
  unsigned long before = zx_ui_update_count();
  zx_ui_selection(4, 4);
  zx_ui_selection(3, 1);
  int token, anchor, caret;
  zx_ui_input_selection_request(&token, &anchor, &caret);
  assert(anchor == 1 && caret == 3);
  assert(!strcmp(view->text, "•••") && view->anchor == 3 && view->cursor == 6);
  assert(zx_ui_update_count() == before);
  // Every place in the mask leads back to the same character of the value.
  const char *value = "a🙂三";
  const size_t bytes[] = {0, 1, 5, 8};
  for (size_t i = 0; i < 4; i++) {
    assert(text_input_masked(value, bytes[i]) == i * 3);
    assert(text_input_unmasked(value, i * 3) == bytes[i]);
  }
}

static void check_activation(void) {
  int index = ui_node_find(zx_ui.bundle, "tall");
  int disabled = ui_node_find(zx_ui.bundle, "disabled");
  assert(index >= 0 && disabled >= 0);
  Node *node = &zx_ui.bundle->node[index];
  assert(node->y + node->h / 2 >= zx_ui.bundle->scene.h);
  assert(zx_ui_activate(index));
  verify("tall", "Long entry", 10, 10);
  zx_ui_selection(1, 3);
  assert(zx_ui_activate(index));
  assert(!zx_ui_activate(disabled));
  verify("tall", "Long entry", 1, 3);
}

static void check_rich_editor(ZxRuntime *r) {
  focus_field("rich");
  zx_ui_selection(7, 8);
  zx_ui_text_selection(zx_utf8(r, "alpha typo omega"), 8, 8);
  verify("rich", "alpha typo omega", 8, 8);
  for (int i = 0; i < 3; i++) {
    zx_ui_update();
    verify("rich", "alpha typo omega", 8, 8);
  }
  assert(zx_ui_key_event(0xffbf, "F2"));
  verify("rich", "alpha typo omega!", 8, 8);
  // A command reads the component selection, not only the native field's
  // retained caret. This catches a controlled reparse resetting that state.
  assert(zx_ui_key_event(0xffc0, "F3"));
  verify("rich", "alpha tyZpo omega!", 9, 9);
}

int main(int argc, char **argv) {
  assert(argc == 2);
  ZxRuntime r = {0};
  zx_load_file(&r, argv[1]);
  zx_start(&r);
  zx_ui_open(&r);
  focus_field("draft");
  check_edits(&r);
  check_password(&r);
  check_activation();
  check_rich_editor(&r);
  zx_ui_close();
  zx_dispose(&r);
  puts("Native editor selection, controlled input, blur and focus passed");
  return 0;
}
