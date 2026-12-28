#include "../../src/zx/ui/internal.h"
#include "../../src/accessibility.h"
#include "../../src/platform/x11/svg.h"
#include "../../src/ui/tree.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int index_of(const char *id) {
  int index = ui_node_find(zx_ui.bundle, id);
  assert(index >= 0);
  return index;
}

static void tap(int x, int y) {
  zx_ui_pointer_down(x, y, "mouse");
  zx_ui_pointer_tap(x, y);
  zx_ui_update();
}

static void click(const char *id) {
  const Node *node = &zx_ui.bundle->node[index_of(id)];
  tap(node->x + node->w / 2, node->y + node->h / 2);
}

// Ignore anonymous layout groups. The modal must hide both openers and expose
// the same named controls in the same order on both paths.
static void check_accessibility(const char *dialog, const char *close,
                                const char *input) {
  const char *save = !strcmp(dialog, "raw") ? "raw-save" : "composed-save";
  const char *ids[] = {dialog, close, input, save};
  const char *roles[] = {"dialog", "button", "textbox", "button"};
  const char *names[] = {"Edit", "Close", "Name", "Save"};
  int seen = 0;
  assert(a11y_build(zx_ui.bundle) == 0);
  for (int i = 0; i < a11y_count(); i++) {
    const A11yNode *node = a11y_node(i);
    if (!node->id_attr) {
      continue;
    }
    assert(seen < 4 && !strcmp(node->id_attr, ids[seen]));
    assert(node->role && !strcmp(node->role, roles[seen]));
    assert(node->name && !strcmp(node->name, names[seen]));
    seen++;
  }
  assert(seen == 4);
}

static void check(const char *dialog, const char *opener, const char *input,
                  const char *close) {
  for (int action = 0; action < 4; action++) {
    click(opener);
    assert(zx_ui.bundle->modal_root == index_of(dialog) + 1);
    assert(!strcmp(zx_ui_focused_input(), input));
    const Node *surface = &zx_ui.bundle->node[index_of(dialog)];
    assert(surface->w == 300 && surface->x > 0 && surface->y > 0);
    assert(surface->x + surface->w <= zx_ui.bundle->scene.w);
    assert(surface->y + surface->h <= zx_ui.bundle->scene.h);
    check_accessibility(dialog, close, input);
    if (action == 0) {
      assert(zx_ui_dismiss());
      zx_ui_update();
    } else if (action == 1) {
      tap(2, zx_ui.bundle->scene.h - 2);
    } else if (action == 2) {
      click(close);
    } else {
      zx_ui_key('x', "x");
      assert(!strcmp(zx_ui_focused_input(), input));
      zx_ui_key(0xff0d, "");
    }
    assert(!zx_ui.bundle->modal_root);
    assert(!*zx_ui_focused_input());
    assert(ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle) == index_of(opener));
  }
}

/* A dialog that fits its content is as wide as that, within its limits. */
static void check_fitted(const char *opener, const char *dialog, int width) {
  click(opener);
  const Node *surface = &zx_ui.bundle->node[index_of(dialog)];
  assert(surface->w == width);
  assert(abs(2 * surface->x + surface->w - zx_ui.bundle->scene.w) <= 1);
  assert(zx_ui_dismiss());
  zx_ui_update();
}

int main(int argc, char **argv) {
  assert(argc == 2);
  FILE *file = fopen(argv[1], "rb");
  assert(file);
  assert(!fseek(file, 0, SEEK_END));
  long size = ftell(file);
  assert(size > 0);
  rewind(file);
  unsigned char *bytes = malloc(size);
  assert(bytes && fread(bytes, 1, size, file) == (size_t)size);
  fclose(file);
  ZxRuntime runtime = {0};
  zx_load(&runtime, bytes, size);
  x11_svg_prepare();
  zx_ui_prepare(&runtime);
  zx_start(&runtime);
  zx_ui_open(&runtime);
  for (int wide = 0; wide < 2; wide++) {
    zx_ui_resize(wide ? 1280 : 390, wide ? 900 : 844);
    zx_ui_frame(1000 + 16 * wide);
    assert(zx_ui.bundle->scene.w == (wide ? 1280 : 390));
    assert(zx_ui.bundle->scene.h == (wide ? 900 : 844));
    check("raw", "open-raw", "raw-name", "raw-close");
    check("composed", "open-composed", "composed-name", "composed-close");
    check_fitted("open-short", "short", 190);
    check_fitted("open-long", "long", 340);
  }
  zx_ui_close();
  zx_dispose(&runtime);
  free(bytes);
}
