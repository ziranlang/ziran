/* clang -O2 -Isrc -idirafter ~/emsdk/upstream/emscripten/cache/sysroot/include \
 *   -ffunction-sections -fdata-sections -Wl,--gc-sections tests/web_cursor_test.c \
 *   src/ui/{pointer,tree,selection,dialog,choice,range,select,labels}.c -lm -o
 * "$TMPDIR/web-cursor"
 */
#include "../src/platform/web/ui.c"
#include <assert.h>

ZxUiState zx_ui;

/* The release dispatches a click and publishes a different target. */
void zx_ui_pointer_tap(int x, int y) {
  zx_ui.pointer.consumed = 1;
  zx_ui.pointer.down = 0;
}

void zx_ui_pointer_up(int x, int y, int cancelled) {
  zx_ui_pointer_tap(x, y);
}

static int cursor(Bundle *b, int target) {
  ui_pointer_sync_target(&zx_ui.pointer, b, target, -1, 0);
  return ui_pointer_cursor(&zx_ui.pointer, b);
}

int main(void) {
  Bundle *b = calloc(1, sizeof *b);
  assert(b);
  b->nnode = 3;
  b->node[0] = (Node){.parent = -1, .event = EVENT_ENTRY};
  b->node[1] = (Node){.parent = 0, .event = 1};
  b->node[2] = (Node){.parent = 1, .event = EVENT_ENTRY, .text_length = 3};
  for (int i = 0; i < b->nnode; i++) {
    b->node[i].pointer_event[0] = EVENT_ENTRY;
  }
  /* A surface may observe pointer presses to wake a scene or track swipes. */
  b->node[0].pointer_event[0] = 1;
  zx_ui.pointer.pressed = "#0";
  release_pointer(8, 20, 30, 0);
  assert(cursor(b, 0) == CURSOR_AUTO);
  assert(cursor(b, 2) == CURSOR_POINTER);
  b->node[2].tag = UI_TAG_input;
  assert(cursor(b, 2) == CURSOR_TEXT);
  b->node[2].sem[0] = (SemAttr){.key = SEM_DISABLED, .type = SEM_BOOL, .int_value = 1};
  b->node[2].nsem = 1;
  assert(cursor(b, 2) == CURSOR_AUTO);
  assert(cursor(b, 1) == CURSOR_POINTER);
  assert(cursor(b, -1) == CURSOR_AUTO);
  zx_ui.pointer.moved = 0;
  release_pointer(8, 20, 30, 1);
  assert(cursor(b, 1) == CURSOR_AUTO);
  free(b);
  puts("Web cursor follows stationary mouse, editor, disabled control and leave");
}
