#include "../../src/zx/ui/internal.h"
#include "../../src/accessibility.h"
#include "../../src/ui/tree.h"
#include "../../src/platform/x11/svg.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int find(const char *id) {
  int index = ui_node_find(zx_ui.bundle, id);
  assert(index >= 0);
  return index;
}

static void click(const char *id) {
  Node *node = &zx_ui.bundle->node[find(id)];
  int x = node->x + node->w / 2, y = node->y + node->h / 2;
  zx_ui_pointer_down(x, y, "touch");
  zx_ui_pointer_tap(x, y);
}

static void activate(const char *id) {
  assert(zx_ui_activate(find(id)));
}

static void editor_layers(const char *id, size_t above) {
  int node = find(id);
  ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, node, 1);
  zx_ui_input_focus(node);
  zx_ui_update();
  assert(zx_ui_input_overlay_count() == above);
  assert(zx_ui_input_overlay(above) == -1);
  assert(zx_ui_input_overlay((size_t)-1) == -1);
  assert(zx_ui_input_overlay(above - 1) == find("player"));
  assert(zx_ui.bundle->scene.editor.paint_after < zx_ui.bundle->scene.npaint);
  int boundary = zx_ui.bundle->scene.editor.paint_after;
  // The lower surface must paint before its editor; upper surfaces follow it.
  assert(boundary > 0);
}

static void player_above(void) {
  int player = find("player"), button = find("player-button");
  const Node *panel = &zx_ui.bundle->node[find("player-panel")];
  const Node *expand = &zx_ui.bundle->node[find("player-expand")];
  const Node *hide = &zx_ui.bundle->node[find("player-hide")];
  assert(expand->x == panel->x + panel->w - 64);
  assert(hide->x == expand->x + 32 && hide->x + hide->w == panel->x + panel->w);
  assert(expand->y == panel->y + 60 && hide->y == expand->y);
  assert(zx_ui.bundle->node[player].popover_order == (int)zx_ui.popovers.count);
  assert(ui_dialog_pointer_allows(zx_ui.bundle, button));
  if (zx_ui.bundle->modal_root) {
    assert(!ui_dialog_allows(zx_ui.bundle, button));
    assert(!ui_dialog_focusable(zx_ui.bundle, button));
    assert(!ui_dialog_pointer_allows(zx_ui.bundle, find("background")));
    assert(a11y_build(zx_ui.bundle) == 0);
    int exposed = 0;
    for (int i = 0; i < a11y_count(); i++) {
      const char *id = a11y_node(i)->id_attr;
      exposed |= id && !strcmp(id, "player-button");
    }
    assert(exposed);
  }
  Node *node = &zx_ui.bundle->node[button];
  int hit = ui_pointer_hit(zx_ui.bundle, node->x + node->w / 2, node->y + node->h / 2);
  assert(ui_node_contains(zx_ui.bundle, player, hit));
}

int main(int argc, char **argv) {
  assert(argc == 2);
  FILE *file = fopen(argv[1], "rb");
  assert(file);
  fseek(file, 0, SEEK_END);
  long size = ftell(file);
  rewind(file);
  unsigned char *bytes = malloc(size);
  assert(fread(bytes, 1, size, file) == (size_t)size);
  fclose(file);
  ZxRuntime runtime = {0};
  zx_load(&runtime, bytes, size);
  x11_svg_prepare();
  zx_start(&runtime);
  zx_ui_open(&runtime);
  player_above();
  editor_layers("dialog-editor", 1);
  click("player-button");
  find("count-1");
  assert(zx_ui.bundle->modal_root == find("first") + 1);
  activate("menu-anchor");
  player_above();
  assert(zx_ui.popovers.count == 2);
  editor_layers("dialog-editor", 2);
  int below_menu = zx_ui.bundle->scene.editor.paint_after;
  editor_layers("menu-editor", 1);
  assert(zx_ui.bundle->scene.editor.paint_after > below_menu);
  // A removed node and out-of-range node must never reach platform hosts.
  int saved = zx_ui.popovers.layers[1].node;
  zx_ui.popovers.layers[1].node = -1;
  assert(zx_ui_input_overlay_count() == 0);
  assert(zx_ui_input_overlay(0) == -1);
  zx_ui.popovers.layers[1].node = zx_ui.bundle->nnode;
  assert(zx_ui_input_overlay_count() == 0);
  zx_ui.popovers.layers[1].node = saved;
  assert(zx_ui_dismiss());
  assert(zx_ui.popovers.count == 1 && zx_ui.bundle->modal_root);
  activate("nested");
  assert(zx_ui.bundle->modal_root == find("second") + 1);
  player_above();
  click("player-button");
  find("count-2");
  assert(zx_ui.bundle->modal_root == find("second") + 1);
  assert(zx_ui_dismiss());
  assert(zx_ui.bundle->modal_root == find("first") + 1);
  player_above();
  assert(zx_ui_dismiss());
  assert(!zx_ui.bundle->modal_root && zx_ui.popovers.count == 1);
  assert(!zx_ui_dismiss());
  player_above();
  click("player-expand");
  find("count-12");
  click("player-hide");
  find("count-32");
  // Breeze's End confirmation is inline within the persistent popover,
  // rather than a new modal. Keep its real buttons above the focused editor.
  editor_layers("background-editor", 1);
  int end = find("inline-end");
  Node *end_node = &zx_ui.bundle->node[end];
  int x = end_node->x + end_node->w / 2;
  int y = end_node->y + end_node->h / 2;
  assert(ui_node_contains(zx_ui.bundle, find("inline-confirmation"),
                          ui_pointer_hit(zx_ui.bundle, x, y)));
  click("inline-cancel");
  assert(ui_node_find(zx_ui.bundle, "inline-confirmation") < 0);
  find("count-32");
  click("player-hide");
  click("inline-end");
  assert(ui_node_find(zx_ui.bundle, "inline-confirmation") < 0);
  find("count-152");
  zx_ui_close();
  zx_dispose(&runtime);
  free(bytes);
  puts("PASS floating player above nested dialogs; pointer isolation, menu dismissal "
       "and modal focus, inline End/Cancel delivery, with the player in the "
       "accessibility tree");
}
