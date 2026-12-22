#include "../../src/platform/image.h"
#include "../../src/zx/ui/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* Types with desktop keys. Steady typing repaints the editor alone and builds the
 * page after a pause; a new line, a moved caret or a plain field build at once. */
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

static int field(const char *tag, int nth) {
  for (int i = 0; i < zx_ui.bundle->nnode; i++) {
    if (ui_node_tag(&zx_ui.bundle->node[i], tag) && !nth--) {
      return i;
    }
  }
  assert(!"field");
  return -1;
}

static void focus(int at) {
  ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, at, 1);
  zx_ui_input_focus(at);
  zx_ui_update();
}

static unsigned long type(ZxRuntime *r, const char *keys) {
  builds(r);
  for (; *keys; keys++) {
    zx_ui_key((unsigned char)*keys, (char[]){*keys, 0});
  }
  return builds(r);
}

static unsigned long press(ZxRuntime *r, unsigned long key) {
  builds(r);
  zx_ui_key(key, "");
  return builds(r);
}

static const char *echo(void) {
  return zx_ui.bundle->node[ui_node_find(zx_ui.bundle, "echo")].text;
}

/* The styled runs must cover exactly the shown text. */
static void check_runs(void) {
  const AppEditor *view = &zx_ui.bundle->scene.editor;
  size_t end = 0;
  for (size_t i = 0; i < view->run_count; i++) {
    assert(view->runs[i].end >= end);
    end = view->runs[i].end;
  }
  assert(!view->run_count || end == strlen(view->text));
}

/* The word drawn bold in the editor. */
static const char *bold(void) {
  static char word[64];
  const AppEditor *view = &zx_ui.bundle->scene.editor;
  size_t start = 0;
  for (size_t i = 0; i < view->run_count; i++) {
    if (view->runs[i].font.weight > view->weight) {
      snprintf(word, sizeof word, "%.*s", (int)(view->runs[i].end - start),
               view->text + start);
      return word;
    }
    start = view->runs[i].end;
  }
  return "";
}

int main(int argc, char **argv) {
  enum { BACKSPACE = 0xff08, LEFT = 0xff51, HOME = 0xff50 };

  assert(argc == 2);
  ZxRuntime r = {0};
  zx_load_file(&r, argv[1]);
  zx_start(&r);
  zx_ui_open(&r);
  const AppEditor *view = &zx_ui.bundle->scene.editor;
  focus(field("textarea", 0));
  press(&r, HOME);
  type(&r, "a");

  assert(type(&r, "bcd") == 0 && !strncmp(view->text, "abcdFirst", 9));
  assert(!strncmp(echo(), "aFirst", 6));
  assert(press(&r, BACKSPACE) == 0 && !strncmp(view->text, "abcFirst", 8));

  assert(zx_ui_frame_delay(100) <= 180);
  usleep(200000);
  builds(&r);
  zx_ui_frame(zx_frame_clock());
  unsigned long refreshed = builds(&r);
  printf("refreshed %lu, pending %d\n", refreshed, zx_ui_pending_text() != NULL);
  assert(refreshed == 1 && !zx_ui_pending_text());
  assert(!strncmp(echo(), "abcFirst line and more words\n", 29));
  assert(!strncmp(view->text, "abcFirst", 8));

  type(&r, "e");
  assert(press(&r, LEFT) == 1 && !strncmp(echo(), "abceFirst", 9));
  type(&r, "X");
  assert(!strncmp(view->text, "abcXeFirst", 10));

  size_t lines = zx_ui.editor_lines;
  unsigned long wrapped = 0;
  int letters = 0;
  while (zx_ui.editor_lines == lines && letters++ < 200) {
    wrapped = type(&r, "w");
  }
  printf("a new line after %d letters built %lu\n", letters, wrapped);
  assert(zx_ui.editor_lines == lines + 1 && wrapped == 1 && !zx_ui_pending_text());

  /* Deleting in the plain end of a formatted line keeps its styles in place. */
  focus(field("textarea", 1));
  press(&r, BACKSPACE);
  unsigned long deleted = press(&r, BACKSPACE);
  deleted += press(&r, BACKSPACE);
  printf("formatted '%s' bold '%s' built %lu\n", view->text, bold(), deleted);
  assert(!strcmp(view->text, "Some bold tail wo") && !strcmp(bold(), "bold"));
  assert(deleted == 0);
  check_runs();

  focus(field("input", 0));
  assert(type(&r, "xyz") == 3 && !strcmp(view->text, "xyz"));
  zx_ui_close();
  zx_dispose(&r);
  puts("editor keys: ok");
  return 0;
}
