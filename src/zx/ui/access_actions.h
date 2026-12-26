#ifndef ZX_UI_ACCESS_ACTIONS_H
#define ZX_UI_ACCESS_ACTIONS_H

#include "internal.h"
#include "../../accessibility.h"
#include <stdlib.h>
#include <string.h>

/* Android identifies an action by number, even after the app reorders its menu.
 * Keep names for the lifetime of the activity, independent of the ZX heap. */
typedef struct ActionName {
  struct ActionName *next;
  int id;
  size_t length;
  uint16_t text[];
} ActionName;

static ActionName *custom_actions;

static void clear_access_actions(void) {
  while (custom_actions) {
    ActionName *next = custom_actions->next;
    free(custom_actions);
    custom_actions = next;
  }
}

static int access_action_id(ZxValue name) {
  static const struct {
    const char *name;
    int id;
  } standard[] = {{"activate", 16},    {"longpress", 32},  {"increment", 4096},
                  {"decrement", 8192}, {"expand", 262144}, {"collapse", 524288}};

  if (name.type != ZX_STRING || !name.heap->length) {
    return 0;
  }
  for (size_t i = 0; i < sizeof standard / sizeof *standard; i++) {
    if (zx_ui_key_is(name, standard[i].name)) {
      return standard[i].id;
    }
  }
  size_t bytes = name.heap->length * sizeof(uint16_t);
  for (ActionName *entry = custom_actions; entry; entry = entry->next) {
    if (entry->length == name.heap->length &&
        !memcmp(entry->text, name.heap->text, bytes)) {
      return entry->id;
    }
  }
  ActionName *entry = malloc(sizeof *entry + bytes);
  if (!entry) {
    zx_error("out of memory");
  }
  entry->next = custom_actions;
  entry->id = custom_actions ? custom_actions->id + 1 : 0x3f000000;
  entry->length = name.heap->length;
  memcpy(entry->text, name.heap->text, bytes);
  custom_actions = entry;
  return entry->id;
}

static ZxValue access_record(const A11yNode *node) {
  if (!node || node->id <= 0 || node->source < 0 ||
      node->source >= zx_ui.bundle->nnode ||
      (node->flags & (A11Y_DISABLED | A11Y_INERT))) {
    return zx_void();
  }
  int slot = zx_ui.bundle->node[node->source].access_actions;
  if (slot == EVENT_ENTRY || (size_t)slot >= zx_ui.events.heap->length) {
    return zx_void();
  }
  return zx_ui.events.heap->items[slot];
}

static ZxValue access_items(ZxValue record) {
  return record.type == ZX_OBJECT ? zx_ui_get(record, "items") : zx_void();
}

static int perform_access_action(const A11yNode *node, int action) {
  ZxValue record = access_record(node), items = access_items(record);
  if (!action || items.type != ZX_ARRAY) {
    return 0;
  }
  for (size_t i = 0; i < items.heap->length; i++) {
    ZxValue item = items.heap->items[i];
    if (item.type != ZX_OBJECT) {
      continue;
    }
    ZxValue name = zx_ui_get(item, "name");
    if (access_action_id(name) == action) {
      /* A declared action consumes the request even without a listener. Android
       * also gives adjustable controls their normal range step after the event. */
      int source = node->source;
      int step = node->role && !strcmp(node->role, "slider")
                     ? (action == 4096) - (action == 8192)
                     : 0;
      ZxValue handler = zx_ui_get(record, "perform");
      if (handler.type == ZX_FUNCTION) {
        zx_call(zx_ui.runtime, handler, &name, 1);
      }
      if (step && zx_ui_range(source, 0, step)) {
        return 1;
      }
      if (handler.type == ZX_FUNCTION) {
        zx_ui_update();
      }
      return 1;
    }
  }
  return 0;
}
#endif
