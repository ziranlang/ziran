/* Lazily materialized document handles. A lookup and a walk through children
 * must agree on object identity. Keep only entries for mounted elements. */
#include "../../ui/semantic_names.h"
#include <ctype.h>

enum {
  DOC_INDEX,
  DOC_ID,
  DOC_TAG,
  DOC_ELEMENT,
  DOC_LISTENERS,
  DOC_CHANGES,
  DOC_SCROLL_TOP
};

static ZxValue document_handle(int index);

static Node *document_node(ZxValue entry) {
  int i = (int)entry.heap->items[DOC_INDEX].number;
  Bundle *b = zx_ui.bundle;
  return b && i >= 0 && i < b->nnode ? &b->node[i] : NULL;
}

static void write_attribute(Node *node, int key, ZxValue value) {
  for (int i = 0; i < node->nsem; i++) {
    if (node->sem[i].key == key) {
      memmove(&node->sem[i], &node->sem[i + 1],
              (node->nsem - i - 1) * sizeof *node->sem);
      node->nsem--;
      break;
    }
  }
  if (value.type != ZX_NULL) {
    if (key == SEM_ARIA_HIDDEN &&
        (zx_ui_key_is(value, "true") || zx_ui_key_is(value, "false"))) {
      value = zx_boolean(zx_ui_key_is(value, "true"));
    }
    zx_ui_sem(node, key, value);
  }
}

/* React runs render functions while the new tree is still being walked.
 * Reads through a mounted handle see the last committed scroll position. */
static void snapshot_document_handles(void) {
  if (document_handles.type != ZX_ARRAY) {
    return;
  }
  for (size_t i = 0; i < document_handles.heap->length; i++) {
    ZxValue entry = document_handles.heap->items[i];
    Node *node = document_node(entry);
    entry.heap->items[DOC_SCROLL_TOP] =
        zx_number(node && node->scroll ? node->scroll->y : 0);
  }
}

static void refresh_document_handles(void) {
  if (document_handles.type != ZX_ARRAY) {
    return;
  }
  size_t kept = 0;
  for (size_t i = 0; i < document_handles.heap->length; i++) {
    ZxValue entry = document_handles.heap->items[i], *items = entry.heap->items;
    Node *node = document_node(entry);
    if (!node ||
        !zx_same_value(items[DOC_ID], zx_utf8(zx_ui.runtime, ui_node_id(node)))) {
      char *name = zx_to_utf8(zx_ui.runtime, items[DOC_ID]);
      int found = name && *name ? ui_node_find(zx_ui.bundle, name) : -1;
      free(name);
      items[DOC_INDEX] = zx_number(found);
      node = document_node(entry);
    }
    if (!node || node->tag != items[DOC_TAG].number) {
      items[DOC_INDEX] = zx_number(-1);
      continue;
    }
    ZxValue changes = items[DOC_CHANGES];
    for (size_t k = 0; k < changes.heap->length; k++) {
      if (changes.heap->items[k].type != ZX_VOID) {
        write_attribute(node, (int)k, changes.heap->items[k]);
      }
    }
    document_handles.heap->items[kept++] = entry;
  }
  document_handles.heap->length = kept;
}

static ZxValue handle_attribute(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                size_t count) {
  ZxValue entry = self.heap->items[0];
  Node *node = document_node(entry);
  int op = (int)self.heap->items[1].number;
  if (!node || !count) {
    return zx_null();
  }
  for (int k = 0; k < SEM_KEY_COUNT; k++) {
    if (!ui_semantic_names[k] || !zx_ui_key_is(args[0], ui_semantic_names[k])) {
      continue;
    }
    if (!op) {
      const SemAttr *a = ui_node_attribute(node, k);
      if (!a) {
        return zx_null();
      }
      if (a->type == SEM_STRING) {
        return zx_utf8(r, a->str);
      }
      if (a->type == SEM_BOOL) {
        return zx_utf8(r, a->int_value ? "true" : "false");
      }
      return zx_text(r, zx_number(a->int_value));
    }
    if (strncmp(ui_semantic_names[k], "aria-", 5)) {
      break;
    }
    ZxValue value = op == 1 && count > 1 ? zx_text(r, args[1]) : zx_null();
    zx_set(r, entry.heap->items[DOC_CHANGES], zx_number(k), value);
    write_attribute(node, k, value);
    return zx_void();
  }
  if (op) {
    zx_error("window element attribute mutation requires an ARIA attribute");
  }
  return zx_null();
}

static ZxValue handle_children(ZxRuntime *r, ZxValue self, const ZxValue *args,
                               size_t count) {
  (void)args;
  (void)count;
  Node *node = document_node(self.heap->items[0]);
  ZxValue result = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &result, 1};
  r->roots = &roots;
  for (int i = 0; node && i < node->nkids; i++) {
    int child = node->kids[i];
    if (bundle_tag_valid(zx_ui.bundle->node[child].tag)) {
      zx_array_push(r, result, document_handle(child));
    }
  }
  r->roots = roots.parent;
  return result;
}

static ZxValue handle_contains(ZxRuntime *r, ZxValue self, const ZxValue *args,
                               size_t count) {
  (void)r;
  if (count && args[0].type == ZX_OBJECT && document_handles.type == ZX_ARRAY &&
      !building_tree) {
    for (size_t i = 0; i < document_handles.heap->length; i++) {
      ZxValue entry = document_handles.heap->items[i];
      if (entry.heap->items[DOC_ELEMENT].heap != args[0].heap) {
        continue;
      }
      int parent = (int)self.heap->items[0].heap->items[DOC_INDEX].number;
      for (int j = (int)entry.heap->items[DOC_INDEX].number; j >= 0;
           j = zx_ui.bundle->node[j].parent) {
        if (j == parent) {
          return zx_boolean(1);
        }
      }
    }
  }
  return zx_boolean(0);
}

static ZxValue handle_scroll_top(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                 size_t count) {
  ZxValue entry = self.heap->items[0];
  Node *node = document_node(entry);
  if (!count) {
    if (building_tree) {
      return entry.heap->items[DOC_SCROLL_TOP];
    }
    return zx_number(node && node->scroll ? node->scroll->y : 0);
  }
  if (node && args[0].type == ZX_NUMBER) {
    const char *id = attribute_text(node, SEM_ID);
    double y = args[0].number;
    int top = !(y > 0) ? 0 : y >= INT_MAX ? INT_MAX : (int)y;
    if (id) {
      zx_ui_scroll_element_to(r, id, NULL, &top);
    }
  }
  return zx_void();
}

static ZxValue handle_listener(ZxRuntime *r, ZxValue self, const ZxValue *args,
                               size_t count) {
  if (count < 2 || !zx_ui_key_is(args[0], "scroll") || args[1].type != ZX_FUNCTION) {
    return zx_void();
  }
  ZxValue list = self.heap->items[0].heap->items[DOC_LISTENERS];
  int add = zx_truth(self.heap->items[1]);
  for (size_t i = 0; i < list.heap->length; i++) {
    if (list.heap->items[i].heap == args[1].heap) {
      if (!add) {
        memmove(list.heap->items + i, list.heap->items + i + 1,
                (list.heap->length - i - 1) * sizeof(ZxValue));
        list.heap->length--;
      }
      return zx_void();
    }
  }
  if (add) {
    zx_array_push(r, list, args[1]);
  }
  return zx_void();
}

int zx_ui_notify_scroll(int index) {
  if (document_handles.type != ZX_ARRAY) {
    return 0;
  }
  ZxRuntime *r = zx_ui.runtime;
  for (size_t i = 0; i < document_handles.heap->length; i++) {
    ZxValue *entry = document_handles.heap->items[i].heap->items;
    if (entry[DOC_INDEX].number != index) {
      continue;
    }
    ZxValue list = entry[DOC_LISTENERS];
    if (!list.heap->length) {
      return 0;
    }
    ZxValue keys[] = {zx_utf8(r, "type"), zx_utf8(r, "target"),
                      zx_utf8(r, "currentTarget")};
    ZxValue values[] = {zx_utf8(r, "scroll"), entry[DOC_ELEMENT], entry[DOC_ELEMENT]};
    ZxValue guard[] = {zx_object(r, keys, values, 3),
                       zx_array(r, list.heap->items, list.heap->length)};
    ZxRoots roots = {r->roots, guard, 2};
    r->roots = &roots;
    for (size_t j = 0; j < guard[1].heap->length; j++) {
      zx_call(r, guard[1].heap->items[j], guard, 1);
    }
    r->roots = roots.parent;
    return 1;
  }
  return 0;
}

static void handle_property(ZxRuntime *r, ZxValue object, const char *name,
                            ZxValue access, int writable) {
  ZxValue names[] = {zx_utf8(r, "get"), zx_utf8(r, "set")},
          methods[] = {access, access};
  ZxValue prop[] = {object, zx_utf8(r, name),
                    zx_object(r, names, methods, writable ? 2 : 1)};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_DEFINE), prop, 3);
}

static ZxValue document_handle(int index) {
  ZxRuntime *r = zx_ui.runtime;
  Node *node = &zx_ui.bundle->node[index];
  if (document_handles.type != ZX_ARRAY) {
    document_handles = zx_array(r, NULL, 0);
    binding_roots(0);
  }
  for (size_t i = 0; i < document_handles.heap->length; i++) {
    ZxValue *items = document_handles.heap->items[i].heap->items;
    if (items[DOC_INDEX].number == index && items[DOC_TAG].number == node->tag &&
        zx_same_value(items[DOC_ID], zx_utf8(r, ui_node_id(node)))) {
      ZxValue fresh = element_handle(index);
      zx_set(r, items[DOC_ELEMENT], zx_utf8(r, "value"), zx_ui_get(fresh, "value"));
      zx_set(r, items[DOC_ELEMENT], zx_utf8(r, "focus"), zx_ui_get(fresh, "focus"));
      return items[DOC_ELEMENT];
    }
  }
  ZxValue obj = element_handle(index);
  ZxValue items[] = {
      zx_number(index),     zx_ui_get(obj, "id"), zx_number(node->tag), obj,
      zx_array(r, NULL, 0), zx_array(r, NULL, 0), zx_number(0)};
  ZxValue entry = zx_array(r, items, sizeof items / sizeof *items);
  zx_array_push(r, document_handles, entry);
  char tag[128];
  snprintf(tag, sizeof tag, "%s", ui_elements[node->tag].name);
  for (char *c = tag; *c; c++) {
    *c = (char)toupper((unsigned char)*c);
  }
  zx_set(r, obj, zx_utf8(r, "tagName"), zx_utf8(r, tag));
  const char *type = attribute_text(node, SEM_TYPE);
  if (type) {
    zx_set(r, obj, zx_utf8(r, "type"), zx_utf8(r, type));
  }
  zx_set(r, obj, zx_utf8(r, "contains"),
         zx_native_closure(r, handle_contains, &entry, 1));
  const char *methods[] = {"getAttribute", "setAttribute", "removeAttribute"};
  for (int i = 0; i < 3; i++) {
    ZxValue captured[] = {entry, zx_number(i)};
    zx_set(r, obj, zx_utf8(r, methods[i]),
           zx_native_closure(r, handle_attribute, captured, 2));
  }
  for (int i = 0; i < 2; i++) {
    ZxValue captured[] = {entry, zx_boolean(i)};
    zx_set(r, obj, zx_utf8(r, i ? "addEventListener" : "removeEventListener"),
           zx_native_closure(r, handle_listener, captured, 2));
  }
  handle_property(r, obj, "children", zx_native_closure(r, handle_children, &entry, 1),
                  0);
  handle_property(r, obj, "scrollTop",
                  zx_native_closure(r, handle_scroll_top, &entry, 1), 1);
  return obj;
}

ZxValue zx_ui_active_element(void) {
  int index = zx_ui.bundle ? ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle) : -1;
  return index >= 0 ? document_handle(index) : zx_null();
}
