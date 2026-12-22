#include "../../src/platform/image.h"
#include "../../src/zx/ui/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Counts how often the whole view is built. A page editor must not add a
 * second build when it appears, and steady typing must not build at all. */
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

static unsigned long builds(ZxRuntime *r) {
  static unsigned long seen;
  unsigned long now = (unsigned long)r->jsx_generation, count = now - seen;
  seen = now;
  return count;
}

static int node(const char *id) {
  return ui_node_find(zx_ui.bundle, id);
}

static unsigned long click(ZxRuntime *r, const char *id) {
  const Node *n = &zx_ui.bundle->node[node(id)];
  builds(r);
  zx_ui_click(n->x + n->w / 2, n->y + n->h / 2);
  return builds(r);
}

int main(int argc, char **argv) {
  assert(argc == 2);
  ZxRuntime r = {0};
  zx_load_file(&r, argv[1]);
  zx_start(&r);
  builds(&r);
  zx_ui_open(&r);
  unsigned long opened = builds(&r);
  unsigned long hidden = click(&r, "cover");
  assert(node("covering") >= 0);
  unsigned long shown = click(&r, "cover");
  int field = node("page");
  assert(field >= 0);
  ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, field, 1);
  zx_ui_input_focus(field);
  zx_ui_update();
  const char *drafts[] = {"First line,", "First line, s", "First line, st"};
  zx_ui_text_selection(zx_utf8(&r, drafts[0]), 11, 11);
  builds(&r);
  zx_ui_text_selection(zx_utf8(&r, drafts[1]), 13, 13);
  zx_ui_text_selection(zx_utf8(&r, drafts[2]), 14, 14);
  unsigned long typed = builds(&r);
  assert(!strcmp(zx_ui_pending_text(), drafts[2]));
  printf("opened %lu hidden %lu shown %lu typed %lu\n", opened, hidden, shown, typed);
  assert(opened == 1 && hidden == 1 && shown == 1 && typed == 0);
  zx_ui_close();
  zx_dispose(&r);
  return 0;
}
