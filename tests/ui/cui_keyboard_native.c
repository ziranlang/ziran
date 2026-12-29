#include "../../src/zx/ui/internal.h"
#include "../../src/ui/tree.h"
#include <assert.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void zx_cui_register(ZxRuntime *, void *);
void zx_view_prepare(ZxRuntime *);

static int control(const char *tag, const char *label) {
  for (int i = 0; i < zx_ui.bundle->nnode; i++) {
    const Node *node = &zx_ui.bundle->node[i];
    if (ui_node_tag(node, tag) &&
        !strcmp(zx_ui_node_string(node, SEM_ARIA_LABEL), label)) {
      return i;
    }
  }
  assert(!"missing semantic control");
  return -1;
}

static void expect(const char *label) {
  for (int i = 0; i < zx_ui.bundle->nnode; i++) {
    const Node *node = &zx_ui.bundle->node[i];
    if (node->text && !strcmp(node->text, label)) {
      return;
    }
  }
  fprintf(stderr, "Missing native CUI text: %s\n", label);
  abort();
}

/* Semantic boxes are CSS text, which uses a decimal point in every locale. */
static void expect_box(int index) {
  AppClip box = ui_node_window_box(zx_ui.bundle, index);
  assert(box.x > 0 && box.y > 0 && box.w > 0 && box.h > 0);
}

int main(int argc, char **argv) {
  assert(argc == 2);
  assert(setlocale(LC_NUMERIC, ""));
  FILE *file = fopen(argv[1], "rb");
  assert(file);
  fseek(file, 0, SEEK_END);
  long length = ftell(file);
  rewind(file);
  unsigned char *bytes = malloc(length);
  assert(bytes && fread(bytes, 1, length, file) == (size_t)length);
  fclose(file);
  ZxRuntime runtime = {0};
  zx_load(&runtime, bytes, length);
  zx_view_prepare(&runtime);
  zx_cui_register(&runtime, NULL);
  zx_start(&runtime);
  zx_ui_open(&runtime);
  zx_ui_frame(16);
  zx_ui_frame(32);
  expect("Samples 3 at 25");
  expect_box(control("button", "Record"));
  ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, control("button", "Record"), 1);
  zx_ui_key(0xff0d, "");
  zx_ui_frame(48);
  expect("Samples 4 at 25");
  zx_ui_key(' ', " ");
  zx_ui_frame(64);
  expect("Samples 5 at 25");
  zx_ui_activate(control("button", "Theme"));
  zx_ui_frame(80);
  ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, control("button", "Record"), 1);
  zx_ui_key(0xff0d, "");
  zx_ui_frame(96);
  expect("Samples 6 at 25");
  zx_ui_frame(112);
  expect("Samples 6 at 25");
  // The host publishes decimal points even when the display uses a comma.
  assert(zx_ui_range(control("input", "Gain"), 37.75, 0));
  zx_ui_frame(128);
  expect("Samples 6 at 38");
  zx_ui_frame(144);
  assert(zx_ui.bundle->node[control("input", "Gain")].range->value == 37.75);
  zx_ui_close();
  zx_dispose(&runtime);
  free(bytes);
  printf("Native CUI Enter, Space, refocus and single activation passed with decimal "
         "sign %s\n",
         localeconv()->decimal_point);
}
