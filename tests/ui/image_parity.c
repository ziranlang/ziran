/* Compare actual compiled views and their event results without a display. */
#include "../../src/zx/ui/internal.h"
#include "../../src/zx/events.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

void zx_view_prepare(ZxRuntime *);

static int has_click(const Node *node) {
  return node->event >= 0 && node->event != 0xffff &&
         (size_t)node->event < zx_ui.events.heap->length;
}

static void quoted(const char *text) {
  putchar('"');
  for (const unsigned char *p = (const unsigned char *)(text ? text : ""); *p; p++) {
    if (*p == '"' || *p == '\\') {
      putchar('\\');
      putchar(*p);
    } else if (*p < 32) {
      printf("\\u%04x", *p);
    } else {
      putchar(*p);
    }
  }
  putchar('"');
}

static void snapshot(int step) {
  const Bundle *bundle = zx_ui.bundle;
  printf("{\"step\":%d,\"nodes\":[", step);
  for (int i = 0; i < bundle->nnode; i++) {
    const Node *node = &bundle->node[i];
    const Style *style = &bundle->style[node->style_id];
    printf("%s{\"tag\":", i ? "," : "");
    quoted(node->tag > 0 && node->tag < UI_TAG_LIMIT ? ui_elements[node->tag].name
                                                     : "");
    printf(",\"text\":");
    quoted(node->text);
    printf(",\"parent\":%d,\"click\":%d,\"style\":[%lu,%lu,%u,%u,%u,%u,%u,%d,%d,%d",
           node->parent, has_click(node), style->bg, style->color, style->size,
           style->weight, style->display, style->direction, style->align, style->width,
           style->height, style->gap);
    for (int edge = 0; edge < 4; edge++) {
      printf(",%d,%d", style->margin[edge], style->padding[edge]);
    }
    printf("],\"semantics\":{");
    int first = 1;
    for (int key = 0; key < SEM_KEY_COUNT; key++) {
      for (int entry = 0; entry < node->nsem; entry++) {
        const SemAttr *attr = &node->sem[entry];
        if (attr->key != key) {
          continue;
        }
        printf("%s\"%d\":[%u,", first ? "" : ",", key, attr->type);
        first = 0;
        if (attr->type == SEM_STRING) {
          quoted(attr->str);
        } else {
          printf("%d", attr->int_value);
        }
        printf("]");
      }
    }
    printf("}}");
  }
  puts("]}");
}

int main(int argc, char **argv) {
  assert(argc == 2 || argc == 3);
  int clicks = argc == 3 ? atoi(argv[2]) : 2;
  assert(clicks >= 0 && clicks <= 2);
  FILE *file = fopen(argv[1], "rb");
  assert(file);
  assert(!fseek(file, 0, SEEK_END));
  long size = ftell(file);
  assert(size > 0);
  rewind(file);
  unsigned char *bytes = malloc((size_t)size);
  assert(bytes && fread(bytes, 1, (size_t)size, file) == (size_t)size);
  fclose(file);
  ZxRuntime runtime = {0};
  zx_load(&runtime, bytes, (size_t)size);
  zx_view_prepare(&runtime);
  zx_start(&runtime);
  css_reset();
  zx_ui.runtime = &runtime;
  zx_ui.bundle = calloc(1, sizeof *zx_ui.bundle);
  assert(zx_ui.bundle);
  for (int step = 0; step <= clicks; step++) {
    zx_ui_tree_refresh();
    snapshot(step);
    if (step == clicks) {
      break;
    }
    int clickable = -1;
    for (int i = 0; i < zx_ui.bundle->nnode; i++) {
      const Node *node = &zx_ui.bundle->node[i];
      if (has_click(node)) {
        clickable = i;
        break;
      }
    }
    assert(clickable >= 0);
    int event = zx_ui.bundle->node[clickable].event;
    zx_event_call(&runtime, zx_ui.events.heap->items[event],
                  zx_click_event(&runtime, 0, 0, 1, 0));
  }
  return 0;
}
