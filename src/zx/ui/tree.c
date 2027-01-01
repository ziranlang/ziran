#include "internal.h"
#include "builder.h"
#include "../events.h"
#include "../styles.h"
#include "../../ui/svg.h"
#include "../../ui/bidi.h"
#include "../../ui/scene3d.h"
#include "../scene3d_values.h"
#include "../../ui/css/internal.h"
#include "../../ui/css/tree_selectors.h"
#include "../../ui/layout/internal.h"
#include "../../platform/compat.h"
#include <stdlib.h>
#include <math.h>
#include <limits.h>
#include <string.h>
#include <strings.h>

typedef struct {
  CssNode css;
  Style base;
  FrameStyle frame;
  uint64_t style_identity;
  unsigned char first_pass, binding_pass;
  /* During build, the next old child to visit. In a snapshot, the subtree end. */
  int next_child;
} StyleInput;

/* The tables of each element (retained, bindings, regions) have
 * memory for their first tree_ready entries; zx_ui_tree_fit gives them more. */
static StyleInput *retained;
static int tree_ready;
static CssNode html_css = {.tag = "html", .id = "", .classes = ""};
static CssNode body_css = {.tag = "body", .id = "", .classes = ""};
static Style html_style, body_style;

const CssNode *zx_ui_css_node(int index) {
  return &retained[index].css;
}

const Style *zx_ui_document_style(int body) {
  return body ? &body_style : &html_style;
}

static void compute_document_styles(int link_children) {
  Bundle *b = zx_ui.bundle;
  html_css.parent = NULL;
  html_css.first_child = &body_css;
  html_css.child_elements = 1;
  html_css.child_count = 1;
  html_css.computed = &html_style;
  body_css.parent = &html_css;
  body_css.first_child =
      link_children && b && b->nrootkids ? &retained[b->rootkids[0]].css : NULL;
  body_css.child_elements = link_children && b ? b->nrootkids : 0;
  body_css.child_count = link_children && b ? b->nrootkids : 0;
  body_css.computed = &body_style;
  css_compute(&html_css, &html_style);
  css_compute(&body_css, &body_style);
}

static char *document_css;

/* An html element makes the window a page and is the root of its document. The two
 * that stand for the document of a window then match no rule. */
static void begin_page(void) {
  if (!*html_css.tag) {
    return;
  }
  html_css.tag = body_css.tag = "";
  css_document_text(NULL);
  css_page();
  css_document_text(document_css);
}

/* Producers and vnodes live in one traced array, separate from event indices. */
/* Where the walk stands: the slots and keys on the way to an element, and the same
 * without the last slot, which a key replaces. Empty children keep their slots, so a
 * sibling that comes or goes does not rename the others. */
typedef struct BuildPlace {
  uint64_t slot, group;
} BuildPlace;

static BuildPlace build_place;

typedef struct {
  size_t first, end;
  size_t scene_slot; /* One-based index into the same rooted event range. */
  BuildPlace place;
  int end_node;
  int transform_only;
} UiBinding;

static UiBinding *bindings;
static ZxValue binding_values;
static int building_bindings;
static int building_tree;

/* Host element handles. ref_state survives across builds; its entries hold
 * {ref, cleanup, handle, mounted}. ref_seen and transition_watch are rebuilt
 * on every build pass. binding_roots keeps all of them reachable. */
static ZxValue ref_state, ref_seen, transition_watch, document_handles;
static char **error_fired;
static size_t error_fired_count, error_fired_capacity;

typedef struct {
  Node node;
  StyleInput input;
  UiBinding binding;
  Style paint, placeholder;
  int reused;
} BindingBackup;

static BindingBackup *binding_backup;
static size_t binding_capacity;
static int binding_first, binding_limit, binding_style_limit, binding_invalid;

/* Only published nodes share this sentinel. During construction NULL still
   means the next text child can transfer its allocation directly. */
static char empty_text[] = "";

typedef struct {
  ZxValue token;
  unsigned long revision;
  int end, style;
  size_t first_event, end_event, token_slot;
  int provider_images, scenes;
} NativeRegion;

/* The reference on a node before this build. */
typedef struct {
  int node;
  ZxValue ref;
} PriorRef;

static PriorRef *prior_refs;
static size_t prior_ref_count, prior_ref_capacity;
static UiBinding *prior_bindings;
static ZxValue prior_binding_values;

static NativeRegion *regions;

/* The prior tree has prior_capacity entries, and its index of regions twice as
 * many slots, a power of two. */
static Node *prior_nodes;
static StyleInput *prior_styles;
static size_t prior_style_capacity;
static int paged_tree, style_count, next_root;
/* Both builders style a node as they create it. Once the complete tree is
 * linked, only structural selectors and inheritance can change those styles.
 * A new stylesheet or viewport also invalidates nodes outside a binding. */
static unsigned long styled_revision;
static unsigned char structural_candidate[BUNDLE_MAX_NODE];
static CssNames linked_names;
static int names_ready;

static void linked_style_pass(void) {
  css_cache_tree(1);
  if (names_ready) {
    css_relation_names(&linked_names);
  }
}

static NativeRegion *prior_regions;
/* Frame entries hold indices only. Their handlers stay in prior_events. */
static ZxUiFrames prior_frames;

static struct RegionSlot {
  ZxHeap *token;
  int index;
} *prior_region_index;

static size_t region_slots;

static int region_count;

static size_t region_slot(ZxHeap *token) {
  uintptr_t address = (uintptr_t)token >> 4;
  size_t slot = (address ^ (address >> 11)) & (region_slots - 1);
  while (prior_region_index[slot].token && prior_region_index[slot].token != token) {
    slot = (slot + 1) & (region_slots - 1);
  }
  return slot;
}

/* Keep at most one window of explicitly memoized rows across short visits
   to other views. Repeated rebuilds without a list expire it. */
enum { REGION_LIFETIME = 32 };

static int prior_count, prior_age;
static size_t prior_capacity;
static unsigned char transferred[BUNDLE_MAX_NODE];
static ZxValue prior_events, prior_roots, region_tokens;

static int styles_settled;

static void build(ZxValue value, Node *parent, int depth, const CssNode *css_parent);

static uint64_t place_part(uint64_t place, const void *data, size_t size) {
  for (const unsigned char *p = data; size--; p++) {
    place = (place ^ *p) * 1099511628211u;
  }
  return place;
}

ZxValue zx_ui_element_props(int index) {
  if (index < 0 || binding_values.type != ZX_ARRAY ||
      (size_t)index >= binding_values.heap->length) {
    return zx_void();
  }
  /* A function would make a new element here. */
  ZxValue element = binding_values.heap->items[index];
  return element.type == ZX_OBJECT ? zx_ui_get(element, "props") : zx_void();
}

void zx_ui_name_element(ZxValue packet, const char *name, int index) {
  ZxRoots roots = {zx_ui.runtime->roots, &packet, 1};
  zx_ui.runtime->roots = &roots;
  zx_set(zx_ui.runtime, packet, zx_utf8(zx_ui.runtime, name),
         zx_ui_element_props(index));
  zx_ui.runtime->roots = roots.parent;
}

/* A control without an id gets one that it keeps between two builds. React names its
 * own, by the component that a control belongs to. */
static void name_control(Node *node, ZxValue element) {
  ZxValue place = zx_ui_get(element, "place");
  if (place.type == ZX_STRING) {
    zx_ui_sem(node, SEM_ID, place);
    return;
  }
  char generated[48];
  snprintf(generated, sizeof generated, "ziran-control-%016llx",
           (unsigned long long)build_place.slot);
  zx_ui_sem(node, SEM_ID, zx_utf8(zx_ui.runtime, generated));
}

/* Capture the non-scene inputs by value. A scene-only frame must not silently
 * leave CSS, accessibility, keys or conditional visibility stale. */
static ZxValue scene_snapshot(ZxValue value, int depth) {
  if (depth > 128) {
    zx_error("3D property too deep");
  }
  ZxValue values[] = {zx_ui_evaluate(value), zx_void(), zx_void()};
  ZxRoots roots = {zx_ui.runtime->roots, values, 3};
  zx_ui.runtime->roots = &roots;
  if (values[0].type == ZX_ARRAY || values[0].type == ZX_OBJECT) {
    values[1] = values[0].type == ZX_ARRAY ? zx_array(zx_ui.runtime, NULL, 0)
                                           : zx_object(zx_ui.runtime, NULL, NULL, 0);
    for (size_t i = 0; i < values[0].heap->length; i++) {
      values[2] = scene_snapshot(values[0].heap->items[i], depth + 1);
      ZxValue key =
          values[0].type == ZX_ARRAY ? zx_number((double)i) : values[0].heap->keys[i];
      zx_set(zx_ui.runtime, values[1], key, values[2]);
    }
  } else {
    values[1] = values[0];
  }
  zx_ui.runtime->roots = roots.parent;
  return values[1];
}

static int scene_same(ZxValue a, ZxValue b) {
  if (a.type != b.type) {
    return 0;
  }
  if (a.type == ZX_NUMBER) {
    return !memcmp(&a.number, &b.number, sizeof a.number);
  }
  if (a.type == ZX_BOOLEAN) {
    return a.number == b.number;
  }
  if (a.type == ZX_VOID || a.type == ZX_NULL) {
    return 1;
  }
  if (a.type == ZX_STRING) {
    return a.heap->length == b.heap->length &&
           !memcmp(a.heap->text, b.heap->text, a.heap->length * sizeof(uint16_t));
  }
  if (a.type != ZX_ARRAY && a.type != ZX_OBJECT) {
    return a.heap == b.heap;
  }
  if (a.heap->length != b.heap->length) {
    return 0;
  }
  for (size_t i = 0; i < a.heap->length; i++) {
    if ((a.type == ZX_OBJECT && !scene_same(a.heap->keys[i], b.heap->keys[i])) ||
        !scene_same(a.heap->items[i], b.heap->items[i])) {
      return 0;
    }
  }
  return 1;
}

static ZxValue scene_generic_snapshot(ZxValue props) {
  ZxValue values[] = {props, zx_void(), zx_void()};
  ZxRoots roots = {zx_ui.runtime->roots, values, 3};
  zx_ui.runtime->roots = &roots;
  values[1] = zx_object(zx_ui.runtime, NULL, NULL, 0);
  for (size_t i = 0; i < props.heap->length; i++) {
    char *key = zx_ui_text_value(props.heap->keys[i]);
    if (zx_scene3d_generic_property(key) && strcmp(key, "children") &&
        strncmp(key, "on", 2)) {
      values[2] = scene_snapshot(props.heap->items[i], 0);
      zx_set(zx_ui.runtime, values[1], props.heap->keys[i], values[2]);
    }
    free(key);
  }
  zx_ui.runtime->roots = roots.parent;
  return values[1];
}

/* A literal sceneImmutable=true promises stable props, bindings, events and
 * descendants for this element's lifetime. Keep the original props separately
 * so replacing them or enabling the flag in place still takes a full pass. */
static ZxValue scene_immutable_props(ZxValue props) {
  ZxValue flag = zx_ui_get(props, "sceneImmutable");
  return flag.type == ZX_BOOLEAN && flag.number ? props : zx_void();
}

/* Value snapshots are safe without an opt-in only for scalar properties.
 * Never infer immutability from an array, view, object or closure identity. */
static ZxValue scene_scalar_snapshot(ZxValue props) {
  for (size_t i = 0; i < props.heap->length; i++) {
    int type = props.heap->items[i].type;
    if (props.heap->keys[i].type != ZX_STRING ||
        (type != ZX_NUMBER && type != ZX_BOOLEAN && type != ZX_STRING &&
         type != ZX_NULL && type != ZX_VOID)) {
      return zx_void();
    }
  }
  return zx_object(zx_ui.runtime, props.heap->keys, props.heap->items,
                   props.heap->length);
}

static int scene_leaf(ZxValue value) {
  ZxValue children = zx_ui_get(value, "children");
  return children.type == ZX_VOID || children.type == ZX_NULL ||
         (children.type == ZX_ARRAY && !children.heap->length);
}

/* Recheck keys on every pass. Props can be mutated in place, including
 * removal of a transform or the addition of an event or layout binding. */
static int transform_only(const char *name, ZxValue props) {
  if (props.type != ZX_OBJECT || (strcmp(name, "group") && strcmp(name, "mesh"))) {
    return 0;
  }
  for (size_t i = 0; i < props.heap->length; i++) {
    ZxValue key = props.heap->keys[i];
    if (!zx_ui_key_is(key, "position") && !zx_ui_key_is(key, "rotation") &&
        !zx_ui_key_is(key, "scale") && !zx_ui_key_is(key, "visible") &&
        !zx_ui_key_is(key, "children") && !zx_ui_key_is(key, "suspendWhenHidden")) {
      return 0;
    }
  }
  return 1;
}

static void scene_retain(int index, ZxValue value, ZxValue props) {
  ZxValue entries[] = {value, zx_void(), scene_immutable_props(props), zx_void(),
                       zx_void()};
  ZxRoots roots = {zx_ui.runtime->roots, entries, 5};
  zx_ui.runtime->roots = &roots;
  entries[1] = scene_generic_snapshot(props);
  if (entries[2].type == ZX_VOID && scene_leaf(value)) {
    entries[3] = scene_scalar_snapshot(props);
  }
  entries[4] = zx_array(zx_ui.runtime, entries, 4);
  size_t slot = zx_ui.events.heap->length;
  zx_set(zx_ui.runtime, zx_ui.events, zx_number((double)slot), entries[4]);
  bindings[index].scene_slot = slot + 1;
  zx_ui.runtime->roots = roots.parent;
}

/* Rebind handlers in their existing slots. Adding/removing a handler changes
 * the input topology and is handled by the ordinary tree rebuild. */
static const ZxUiField binding_events[] = {
    {"onClick", offsetof(Node, event)},
    {"onContextMenu", offsetof(Node, context_event)},
    {"onPointerDown", offsetof(Node, pointer_event[0])},
    {"onPointerMove", offsetof(Node, pointer_event[1])},
    {"onPointerUp", offsetof(Node, pointer_event[2])},
    {"onPointerCancel", offsetof(Node, pointer_event[3])},
    {"onPointerEnter", offsetof(Node, pointer_event[4])},
    {"onPointerLeave", offsetof(Node, pointer_event[5])},
    {"onWheel", offsetof(Node, wheel_event)},
    {"onPinch", offsetof(Node, pinch_event)},
    {"onScroll", offsetof(Node, scroll_event)},
    {"onScrollLayout", offsetof(Node, scroll_layout_event)},
    {"onScrollPhase", offsetof(Node, scroll_phase_event)},
    {"onLayout", offsetof(Node, layout_event)},
    {"onSubmit", offsetof(Node, submit_event)},
    {"onToggle", offsetof(Node, toggle_event)},
    {"onKeyDown", offsetof(Node, key_event)},
    {"onDocumentKeyDown", offsetof(Node, document_key_event)},
    {"onClickOutside", offsetof(Node, outside_event)},
    {"accessibilityActions", offsetof(Node, access_actions)},
    {"onCancel", offsetof(Node, cancel_event)},
    {"onDismiss", offsetof(Node, dismiss_event)},
    {"onInput", offsetof(Node, input_event)},
    {"onSelectionChange", offsetof(Node, selection_event)},
    {"onFocus", offsetof(Node, focus_event)},
    {"onFocusCapture", offsetof(Node, focus_within_event)},
    {"onBlur", offsetof(Node, blur_event)},
    {"onBlurCapture", offsetof(Node, blur_within_event)},
    {"onTouch", offsetof(Node, touch_event)},
    {"onResponder", offsetof(Node, responder_event)},
    {"onChange", offsetof(Node, change_event)},
};

static int scene_events(Node *node, int index, ZxValue props) {
  for (size_t i = 0; i < sizeof binding_events / sizeof *binding_events; i++) {
    int slot = *(int *)((char *)node + binding_events[i].key);
    ZxValue handler = zx_ui_get(props, binding_events[i].name);
    int present = binding_events[i].key == offsetof(Node, access_actions)
                      ? handler.type == ZX_OBJECT
                      : handler.type == ZX_FUNCTION;
    if (present != (slot != EVENT_ENTRY)) {
      return 0;
    }
    if (slot != EVENT_ENTRY) {
      zx_set(zx_ui.runtime, zx_ui.events, zx_number(slot), handler);
    }
  }
  ZxValue handler = zx_ui_get(props, "onFrame");
  int slot = -1;
  for (size_t i = 0; i < zx_ui.frames.count; i++) {
    if (zx_ui.frames.items[i].node == index) {
      slot = zx_ui.frames.items[i].event;
      break;
    }
  }
  if ((handler.type == ZX_FUNCTION) != (slot >= 0)) {
    return 0;
  }
  if (slot >= 0) {
    zx_set(zx_ui.runtime, zx_ui.events, zx_number(slot), handler);
  }
  return 1;
}

enum { SCENE_GENERIC = 1, SCENE_EVENTS = 2 };

/* What a pass over the property names finds: values kept in the generic
 * snapshot, or handlers. Most scene elements have neither. */
static int scene_property_kinds(ZxValue props) {
  int kinds = 0;
  for (size_t i = 0; i < props.heap->length; i++) {
    ZxValue key = props.heap->keys[i];
    char name[24];
    if (key.type != ZX_STRING) {
      return SCENE_GENERIC | SCENE_EVENTS;
    }
    /* No generic name reaches the end of the buffer. The open-ended ones are
     * known by their first characters. */
    size_t length =
        key.heap->length < sizeof name - 1 ? key.heap->length : sizeof name - 1;
    for (size_t j = 0; j < length; j++) {
      uint16_t unit = key.heap->text[j];
      name[j] = unit < 128 ? (char)unit : '?';
    }
    name[length] = 0;
    if (!strncmp(name, "on", 2) || !strcmp(name, "accessibilityActions")) {
      kinds |= SCENE_EVENTS;
    } else if (strcmp(name, "children") && zx_scene3d_generic_property(name)) {
      kinds |= SCENE_GENERIC;
    }
  }
  return kinds;
}

static int scene_listens(const Node *node, int index) {
  for (size_t i = 0; i < sizeof binding_events / sizeof *binding_events; i++) {
    if (*(const int *)((const char *)node + binding_events[i].key) != EVENT_ENTRY) {
      return 1;
    }
  }
  for (size_t i = 0; i < zx_ui.frames.count; i++) {
    if (zx_ui.frames.items[i].node == index) {
      return 1;
    }
  }
  return 0;
}

/* Whether the generic values and the set of handlers are still the same. */
static int scene_generic_unchanged(Node *node, int index, ZxValue record,
                                   ZxValue props) {
  int kinds = scene_property_kinds(props);
  ZxValue retained = record.heap->items[1];
  if (!(kinds & SCENE_GENERIC) ? retained.heap->length != 0
                               : !scene_same(retained, scene_generic_snapshot(props))) {
    return 0;
  }
  return kinds & SCENE_EVENTS ? scene_events(node, index, props)
                              : !scene_listens(node, index);
}

static int scene_refresh_node(int index, ZxValue value, int depth);

static int scene_refresh_children(Node *parent, int *child, ZxValue value, int depth) {
  if (depth > 128) {
    zx_error("UI tree too deep");
  }
  value = zx_ui_evaluate(value);
  ZxRoots roots = {zx_ui.runtime->roots, &value, 1};
  zx_ui.runtime->roots = &roots;
  int same = 1;
  if (value.type == ZX_ARRAY) {
    for (size_t i = 0; same && i < value.heap->length; i++) {
      same = scene_refresh_children(parent, child, value.heap->items[i], depth + 1);
    }
  } else if (value.type == ZX_OBJECT) {
    ZxValue when = zx_ui_evaluate(zx_ui_get(zx_ui_get(value, "props"), "when"));
    if (when.type == ZX_VOID || zx_truth(when)) {
      same = *child < parent->nkids &&
             scene_refresh_node(parent->kids[(*child)++], value, depth + 1);
    }
  } else if (value.type != ZX_VOID && value.type != ZX_NULL &&
             value.type != ZX_BOOLEAN) {
    same = 0;
  }
  zx_ui.runtime->roots = roots.parent;
  return same;
}

static int scene_refresh_node(int index, ZxValue value, int depth) {
  Node *node = &zx_ui.bundle->node[index];
  if (!node->scene3d || !bindings[index].scene_slot) {
    return 0;
  }
  ZxValue props = zx_ui_get(value, "props"), tag = zx_ui_get(value, "tag");
  const char *name = ui_elements[node->tag].name;
  if (props.type != ZX_OBJECT || !zx_ui_key_is(tag, name)) {
    return 0;
  }
  ZxValue record = zx_ui.events.heap->items[bindings[index].scene_slot - 1];
  ZxValue immutable = scene_immutable_props(props);
  if (immutable.type == ZX_OBJECT && record.heap->items[0].heap == value.heap &&
      record.heap->items[2].type == ZX_OBJECT &&
      record.heap->items[2].heap == props.heap) {
    return 1;
  }
  if (!node->nkids && scene_same(record.heap->items[3], props) && scene_leaf(value)) {
    if (record.heap->items[0].heap != value.heap) {
      zx_set(zx_ui.runtime, record, zx_number(0), value);
    }
    return 1;
  }
  int simple = transform_only(name, props);
  int reuse = bindings[index].transform_only && simple;
  if (!reuse && !scene_generic_unchanged(node, index, record, props)) {
    return 0;
  }
  /* Opted-in groups have pure descendant bindings. The frame evaluation
   * cache shares this visibility sample with the transform pass below.
   * Refresh the whole subtree on the first visible frame, even after seeks. */
  int suspended = 0;
  if (!strcmp(name, "group")) {
    ZxValue flag = zx_ui_get(props, "suspendWhenHidden");
    if (flag.type == ZX_BOOLEAN && flag.number) {
      ZxValue visible = zx_ui_evaluate(zx_ui_get(props, "visible"));
      suspended = visible.type == ZX_BOOLEAN && !visible.number;
    }
  }
  if (!suspended) {
    int child = 0;
    if (!scene_refresh_children(node, &child, zx_ui_get(value, "children"), depth) ||
        child != node->nkids) {
      return 0;
    }
  }
  Scene3dNode *previous = node->scene3d;
  simple = simple && transform_only(name, props);
  reuse = reuse && simple;
  zx_ui_scene3d_properties(node, name, props, reuse);
  if (!reuse) {
    scene3d_update(previous, node->scene3d);
    node->scene3d = previous;
  }
  bindings[index].transform_only = simple;
  if (record.heap->items[0].heap != value.heap) {
    zx_set(zx_ui.runtime, record, zx_number(0), value);
  }
  if (immutable.type == ZX_OBJECT || record.heap->items[2].type == ZX_OBJECT) {
    zx_set(zx_ui.runtime, record, zx_number(2), immutable);
  }
  /* Once a leaf starts changing, avoid allocating snapshots each frame. */
  if (record.heap->items[3].type == ZX_OBJECT) {
    zx_set(zx_ui.runtime, record, zx_number(3), zx_void());
  }
  return 1;
}

void zx_ui_invalidate_regions(int index) {
  Bundle *b = zx_ui.bundle;
  for (int i = index; i >= 0; i = b->node[i].parent) {
    if (regions[i].token.type == ZX_ARRAY) {
      regions[i].revision = 0;
      bundle_layout_cache_free(b->node[i].layout_cache);
      b->node[i].layout_cache = NULL;
    }
  }
}

int zx_ui_scene3d_frame(int index, ZxValue result) {
  ZxValue scene = zx_ui_get(result, "scene");
  if (scene.type == ZX_VOID) {
    return -1;
  }
  Node *node = &zx_ui.bundle->node[index];
  if (scene.type != ZX_BOOLEAN || !scene.number || !scene3d_is_root(node->scene3d) ||
      !bindings[index].scene_slot) {
    zx_error("frame scene requires true on a threeCanvas");
  }
  ZxValue record = zx_ui.events.heap->items[bindings[index].scene_slot - 1];
  zx_ui_evaluations_open();
  int same = scene_refresh_node(index, record.heap->items[0], 0);
  zx_ui_evaluations_close();
  zx_ui.runtime->jsx_generation++;
  if (!same) {
    return ZX_FRAME_REBUILD;
  }
  return scene3d_refresh(zx_ui.bundle, index) ? ZX_FRAME_PAINT : ZX_FRAME_IDLE;
}

static void sync_stylesheets(void) {
  ZxValue styles = zx_ui.runtime->styles;
  if (styles.type != ZX_ARRAY || zx_ui.stylesheet_count >= styles.heap->length) {
    return;
  }
  if (document_css) {
    css_document_text(NULL);
  }
  for (; zx_ui.stylesheet_count < styles.heap->length; zx_ui.stylesheet_count++) {
    ZxValue style = styles.heap->items[zx_ui.stylesheet_count];
    if (style.type == ZX_OBJECT) {
      char *scope = zx_ui_text_value(zx_ui_get(style, "scope"));
      char *text = zx_ui_text_value(zx_ui_get(style, "css"));
      css_add_scoped_text(text, scope);
      free(text);
      free(scope);
    } else {
      char *text = zx_ui_text_value(style);
      css_add_text(text);
      free(text);
    }
  }
  if (document_css) {
    css_document_text(document_css);
  }
}

static int sync_document_styles(void) {
  size_t length = 0;
  for (int i = 0; i < zx_ui.bundle->nnode; i++) {
    const Node *node = &zx_ui.bundle->node[i];
    if (node->tag == UI_TAG_style && node->text) {
      length += strlen(node->text) + 1;
    }
  }
  char *css = length ? malloc(length + 1) : NULL;
  if (length && !css) {
    zx_error("out of memory");
  }
  size_t used = 0;
  for (int i = 0; css && i < zx_ui.bundle->nnode; i++) {
    const Node *node = &zx_ui.bundle->node[i];
    if (node->tag == UI_TAG_style && node->text) {
      used += (size_t)sprintf(css + used, "%s\n", node->text);
    }
  }
  if (!strcmp(css ? css : "", document_css ? document_css : "")) {
    free(css);
    return 0;
  }
  free(document_css);
  document_css = css;
  css_document_text(document_css);
  return 1;
}

static int flattens_text(const Node *node, const Style *style) {
  const int kind = ui_elements[node->tag].kind;
  if ((style->flags & STYLE_DISPLAY) && style->display == STYLE_DISPLAY_INLINE) {
    return kind == ELEM_INLINE || kind == ELEM_BLOCK || kind == ELEM_ROW ||
           kind == ELEM_CELL;
  }
  return kind == ELEM_INLINE &&
         (!(style->flags & STYLE_DISPLAY) || style->display == STYLE_DISPLAY_DEFAULT);
}

/* Whether the inline element INDEX has children that aren't a part of its text: 2 with
 * one in the flow, 1 with positioned ones. */
static int inline_boxes(int index) {
  const Bundle *b = zx_ui.bundle;
  int found = 0;
  for (int i = index + 1; i < b->nnode && b->node[i].parent >= index; i++) {
    const Node *node = &b->node[i];
    const Style *style = &retained[i].base;
    if (node->parent != index || node->inline_offset ||
        ui_elements[node->tag].kind == ELEM_NONE ||
        ((style->flags & STYLE_DISPLAY) && style->display == STYLE_DISPLAY_NONE)) {
      continue;
    }
    if (style->position != POSITION_ABSOLUTE && style->position != POSITION_FIXED) {
      return 2;
    }
    found = 1;
  }
  return found;
}

/* The builder and retained cascade must agree about text attachment. */
static int text_field(const Node *node) {
  if (node->tag == UI_TAG_textarea) {
    return 1;
  }
  if (node->tag != UI_TAG_input || choice_kind(node) || range_kind(node)) {
    return 0;
  }
  const char *type = select_string(node, SEM_TYPE);
  return strcasecmp(type, "submit") && strcasecmp(type, "button") &&
         strcasecmp(type, "reset") && strcasecmp(type, "image") &&
         strcasecmp(type, "file") && strcasecmp(type, "hidden");
}

static int text_attachment(const Node *node, const Style *style,
                           const CssNode *css_parent) {
  if (style->position == POSITION_ABSOLUTE || style->position == POSITION_FIXED) {
    return 0;
  }
  if (node->tag == UI_TAG_br) {
    /* It breaks a line whatever its box is said to be, also among flex items. */
    return node->parent >= 0 && !((style->flags & STYLE_DISPLAY) &&
                                  style->display == STYLE_DISPLAY_NONE)
               ? 2
               : 0;
  }
  int flex_item = css_parent && css_parent->computed &&
                  (css_parent->computed->flags & STYLE_DISPLAY) &&
                  (css_parent->computed->display == STYLE_DISPLAY_FLEX ||
                   css_parent->computed->display == STYLE_DISPLAY_GRID);
  int replaced = node->tag == UI_TAG_img || node->tag == UI_TAG_input ||
                 node->tag == UI_TAG_textarea || node->tag == UI_TAG_select ||
                 node->tag == UI_TAG_button;
  if (!flex_item &&
      (style->inline_box || (replaced && (!(style->flags & STYLE_DISPLAY) ||
                                          style->display == STYLE_DISPLAY_INLINE)))) {
    return 1;
  }
  if (flex_item || !flattens_text(node, style)) {
    return 0;
  }
  /* With a block inside it is a block, and with positioned parts an object. */
  static const int attachment[] = {2, 1, 0};
  return attachment[inline_boxes((int)(node - zx_ui.bundle->node))];
}

/* Whether the element INDEX is another part of its parent's text than its style says.
 */
static int misplaced(int index) {
  const Node *node = &zx_ui.bundle->node[index];
  const int attached = node->inline_object ? 1 : node->inline_offset ? 2 : 0;
  const int wanted =
      text_attachment(node, &retained[index].base, retained[index].css.parent);
  return attached != wanted && !(wanted == 1 && node->parent < 0);
}

static void apply_frame_style(const FrameStyle *frame, Style *style) {
  if (frame->moved) {
    style->transform_set = frame->transform_set;
    memcpy(style->transform, frame->transform, sizeof style->transform);
    memcpy(style->translate_percent, frame->percent, sizeof style->translate_percent);
  }
  if (frame->faded) {
    style->opacity = frame->opacity;
    style->opacity_set = 1;
  }
}

/* Keep the pointer pass sequential even when the scene and computed styles
 * span many pages. A parent precedes its children, so parent + 1 fits in a
 * node index and zero denotes the window. */
enum {
  POINTER_BITS =
      CSS_HOVER | CSS_ACTIVE | CSS_FOCUS | CSS_FOCUS_VISIBLE | CSS_FOCUS_WITHIN
};

_Static_assert(POINTER_BITS <= UINT8_MAX,
               "pointer states must fit the interaction index");

static struct {
  uint16_t parent;
  uint8_t state;
  uint8_t field : 1, motion : 1;
} interaction[BUNDLE_MAX_NODE];

static void index_interaction(int i) {
  zx_ui_motion_invalidate(i);
  const Node *node = &zx_ui.bundle->node[i];
  interaction[i].parent = (uint16_t)(node->parent + 1);
  interaction[i].state = retained[i].css.state & POINTER_BITS;
  interaction[i].field = !!node->placeholder_style;
  interaction[i].motion = !!retained[i].base.motion;
}

static void apply_style(int index) {
  zx_ui_motion_invalidate(index);
  Node *node = &zx_ui.bundle->node[index];
  CssNode *css = &retained[index].css;
  Style *base = &retained[index].base;
  /* A linked-tree, direction or interaction pass can produce a different
   * style from the one needed while attaching text in a new tree. */
  retained[index].first_pass = retained[index].binding_pass = 0;
  css->computed = NULL;
  css_compute(css, base);
  if (node->parent < 0 && flattens_text(node, base)) {
    /* The window has no line of text, so a text element directly in it is a block. */
    base->flags |= STYLE_DISPLAY;
    base->display = STYLE_DISPLAY_BLOCK;
  }
  if (node->opener == OPENER_GIVEN) {
    /* Selectors don't see this title, but it looks like a summary. */
    base->list_type = LIST_DISCLOSURE_CLOSED;
    base->list_position = LIST_INSIDE;
  }
  apply_frame_style(&retained[index].frame, base);
  css->computed = base;
  if (!building_bindings) {
    interaction[index].motion = !!base->motion;
  }
  if (node->placeholder_style) {
    CssNode pseudo = *css;
    if (!(node->selection_style & 4)) {
      Style paint;
      pseudo.pseudo_element = "selection";
      css_compute(&pseudo, &paint);
      node->selection_style =
          ((paint.flags & STYLE_BG) ? 1 : 0) | ((paint.flags & STYLE_COLOR) ? 2 : 0);
      node->selection_bg = paint.bg;
      node->selection_color = paint.color;
    }
    pseudo.pseudo_element = "placeholder";
    css_compute(&pseudo, &zx_ui.bundle->style[node->placeholder_style - 1]);
  }
  if (node->dialog_open) {
    CssNode pseudo = *css;
    Style paint;
    pseudo.pseudo_element = "backdrop";
    css_compute(&pseudo, &paint);
    node->dialog_backdrop = !(paint.flags & STYLE_BG) || paint.bg == STYLE_TRANSPARENT
                                ? 0
                                : ((unsigned int)(paint.bg & 0xffffff) << 8) |
                                      style_background_alpha(paint.bg);
  }
}

/* Successful binding edits preserve every tag. Only a full build can add
 * the first select or option, or remove the last one. */
static int has_select_nodes;

/* Which options a list box shows as chosen is known once all of them exist. */
static void prepare_selects(void) {
  Bundle *b = zx_ui.bundle;
  has_select_nodes = 0;
  select_prepare(&zx_ui.dropdown, b);
  int active = zx_ui.dropdown.marked ? select_active(&zx_ui.dropdown, b) : -1;
  for (int i = 0; i < b->nnode; i++) {
    Node *node = &b->node[i];
    index_interaction(i);
    has_select_nodes |= node->tag == UI_TAG_select || node->tag == UI_TAG_option;
    if (!node->select_listed || node->tag != UI_TAG_option) {
      continue;
    }
    unsigned state = node->control_state &
                     ~(unsigned)(CSS_CHECKED | CSS_DISABLED | CSS_ENABLED | CSS_MARKED);
    state |= (node->select_picked ? CSS_CHECKED : 0) |
             (node->select_disabled ? CSS_DISABLED : CSS_ENABLED) |
             (i == active ? CSS_MARKED : 0);
    if (state != node->control_state) {
      node->control_state = retained[i].css.state = state;
      apply_style(i);
      b->style[node->style_id] = retained[i].base;
    }
  }
}

ZxRestyle zx_ui_tree_restyle(int keep_scene) {
  const unsigned pointer_states = POINTER_BITS;
  if (!styles_settled) {
    return ZX_RESTYLE_REBUILD;
  }
  ZxRestyle result = ZX_RESTYLE_SAME;
  int related_change = 0;
  unsigned relative = css_relative_states() & pointer_states;
  if (relative) {
    for (int i = 0; i < zx_ui.bundle->nnode; i++) {
      if ((interaction[i].state ^ zx_ui.pointer.state[i]) & relative) {
        related_change = 1;
        break;
      }
    }
  }
  int stale_candidates = related_change && styled_revision != css_revision();
  if (related_change) {
    /* :has() may read a later node. Publish every CSS state before matching
       relatives. Keep the old control states for local selectors below. */
    for (int i = 0; i < zx_ui.bundle->nnode; i++) {
      if (interaction[i].state == zx_ui.pointer.state[i]) {
        continue;
      }
      unsigned state =
          (retained[i].css.state & ~pointer_states) | zx_ui.pointer.state[i];
      retained[i].css.state = state;
    }
  }
  static unsigned char inherited[BUNDLE_MAX_NODE], selectors[BUNDLE_MAX_NODE];
  memset(inherited, 0, (size_t)zx_ui.bundle->nnode);
  memset(selectors, 0, (size_t)zx_ui.bundle->nnode);
  linked_style_pass();
  for (int i = 0; i < zx_ui.bundle->nnode; i++) {
    int parent = (int)interaction[i].parent - 1;
    int ancestor_changed = parent >= 0 && selectors[parent];
    int rematch = related_change && (stale_candidates || structural_candidate[i]);
    unsigned changed = interaction[i].state ^ zx_ui.pointer.state[i];
    if (!changed && !interaction[i].field && !rematch && !ancestor_changed &&
        !(parent >= 0 && inherited[parent])) {
      continue;
    }
    interaction[i].state = zx_ui.pointer.state[i] & POINTER_BITS;
    Node *node = &zx_ui.bundle->node[i];
    CssNode *css = &retained[i].css;
    unsigned state = (css->state & ~pointer_states) | zx_ui.pointer.state[i];
    if (node->placeholder_style) {
      int editing = zx_ui.focused_input &&
                    !strcmp(zx_ui.focused_input, select_string(node, SEM_ID));
      if (editing != node->editing) {
        node->editing = editing;
        result = ZX_RESTYLE_CHANGED;
      }
    }
    selectors[i] =
        ancestor_changed || (changed && css_state_affects_descendants(css, changed));
    /* A press can change hover, focus and active together. Retain the
     * interaction state for hit testing, but skip the cascade if none of
     * the changed bits can affect this element or its relatives. */
    if (changed && !(changed & ~pointer_states) && !rematch && !selectors[i] &&
        !(parent >= 0 && inherited[parent]) && !node->placeholder_style &&
        !retained[i].base.native_appearance) {
      CssNode probe = *css;
      probe.state = changed;
      if (!css_cache_state(&probe)) {
        css->state = node->control_state = state;
        continue;
      }
    }
    if (rematch || changed || ancestor_changed || (parent >= 0 && inherited[parent])) {
      Style previous = retained[i].base;
      css->state = node->control_state = state;
      Style placeholder;
      if (node->placeholder_style) {
        placeholder = zx_ui.bundle->style[node->placeholder_style - 1];
      }
      unsigned selection = node->selection_style, backdrop = node->dialog_backdrop;
      unsigned long selection_bg = node->selection_bg,
                    selection_color = node->selection_color;
      apply_style(i);
      const Style *base = &retained[i].base;
      inherited[i] = memcmp(&previous, base, sizeof previous) != 0;
      if (inherited[i] || (changed && base->native_appearance) ||
          backdrop != node->dialog_backdrop || selection != node->selection_style ||
          selection_bg != node->selection_bg ||
          selection_color != node->selection_color ||
          (node->placeholder_style &&
           memcmp(&placeholder, &zx_ui.bundle->style[node->placeholder_style - 1],
                  sizeof placeholder))) {
        result = ZX_RESTYLE_CHANGED;
      }
    }
  }
  css_cache_tree(0);
  for (int i = 0; i < zx_ui.bundle->nnode; i++) {
    const int parent = (int)interaction[i].parent - 1;
    if (inherited[i] && (misplaced(i) || (parent >= 0 && misplaced(parent)))) {
      return ZX_RESTYLE_REBUILD;
    }
  }
  if (!keep_scene || result == ZX_RESTYLE_CHANGED) {
    for (int i = 0; i < zx_ui.bundle->nnode; i++) {
      /* Binding and frame edits publish their own styles. Only a changed
       * cascade or a sampled animation can leave the scene off its base.
       * Reset motion before sampling it again, including finished fills. */
      if (inherited[i] || (interaction[i].motion && zx_ui_motion_restore_needed(i))) {
        zx_ui.bundle->style[zx_ui.bundle->node[i].style_id] = retained[i].base;
      }
    }
  }
  return result;
}

static int same_text(const char *a, const char *b) {
  return a == b || (a && b && !strcmp(a, b));
}

/* Whether a selector anywhere could tell a rebuilt node from the one it
 * replaced. Attributes that no selector reads may change freely. */
static int same_selector_inputs(const CssNode *old, const CssNode *next,
                                const char *old_text, const char *next_text) {
  unsigned changed = old->state ^ next->state;
  if ((changed && (changed != CSS_FOCUS_WITHIN || (css_relative_states() & changed) ||
                   css_cache_state(old) != css_cache_state(next))) ||
      !same_text(old->tag, next->tag) || !same_text(old->id, next->id) ||
      !same_text(old->classes, next->classes) ||
      css_text_is_empty(old_text) != css_text_is_empty(next_text)) {
    return 0;
  }
  size_t i = 0, j = 0;
  /* Equal attributes need no selector lookup. Resume filtering at the first
   * difference so unobserved attributes may still be added or removed. */
  while (i < old->attribute_count && i < next->attribute_count &&
         same_text(old->attributes[i].name, next->attributes[i].name) &&
         same_text(old->attributes[i].value, next->attributes[i].value)) {
    i++;
  }
  j = i;
  for (;;) {
    while (i < old->attribute_count &&
           !css_selector_observes_attribute(old->attributes[i].name)) {
      i++;
    }
    while (j < next->attribute_count &&
           !css_selector_observes_attribute(next->attributes[j].name)) {
      j++;
    }
    if (i == old->attribute_count || j == next->attribute_count) {
      return i == old->attribute_count && j == next->attribute_count;
    }
    if (!same_text(old->attributes[i].name, next->attributes[j].name) ||
        !same_text(old->attributes[i].value, next->attributes[j].value)) {
      return 0;
    }
    i++;
    j++;
  }
}

/* A restored subtree can recover after an ancestor mismatch. Only record
 * styles computed before linking siblings, without live frame overrides.
 * Later structural and interaction passes invalidate them in apply_style. */
static void initial_style(int id, const Node *node) {
  StyleInput *input = &retained[id];
  apply_style(id);
  input->style_identity = css_cache_identity(&input->css);
  int reusable = !node->placeholder_style && !node->dialog_open && !node->opener &&
                 !input->frame.moved && !input->frame.faded;
  input->first_pass = !building_bindings && reusable;
  input->binding_pass = building_bindings && reusable;
}

/* Walk the previous sibling list in preorder. A different number of children
 * in one slide does not shift the candidates for the slides that follow it.
 * Only the computed style transfers. Producers, controls and handlers still
 * run, and a mismatch invalidates the whole descendant path. */
static void build_style(int id, Node *node) {
  StyleInput *input = &retained[id];
  CssNode *css = &input->css;
  input->next_child = -1;
  /* Within a fixed mount, reuse only the initial style of the same node
   * under an unchanged path. The initial mount and a previous binding edit
   * both qualify. Linked selectors, interactions and frame overrides clear
   * both flags. A partial pass never supplies the
   * preorder cursor or ancestry token of an ordinary tree build. */
  input->binding_pass = 0;
  if (building_bindings && styled_revision == css_revision()) {
    BindingBackup *previous = &binding_backup[id - binding_first];
    const StyleInput *old = &previous->input;
    if ((old->first_pass || old->binding_pass) &&
        previous->node.parent == node->parent &&
        (id == binding_first ||
         (node->parent >= binding_first &&
          binding_backup[node->parent - binding_first].reused)) &&
        old->css.child_index == css->child_index &&
        same_text(old->css.inline_style, css->inline_style) &&
        same_selector_inputs(&old->css, css, NULL, NULL)) {
      previous->reused = 1;
      input->base = old->base;
      input->first_pass = 0;
      input->binding_pass = 1;
      input->style_identity = 0;
      css->computed = &input->base;
      return;
    }
  }
  if (!building_bindings && style_count && styled_revision == css_revision()) {
    int *cursor = node->parent < 0 ? &next_root : &retained[node->parent].next_child;
    int previous = *cursor;
    if (previous >= 0 && previous < style_count) {
      const StyleInput *old = &prior_styles[previous];
      int end = old->next_child;
      *cursor = end > previous && end < style_count &&
                        prior_styles[end].css.parent == old->css.parent
                    ? end
                    : -1;
      if (old->first_pass && old->css.child_index == css->child_index &&
          same_text(old->css.inline_style, css->inline_style) &&
          same_selector_inputs(&old->css, css, NULL, NULL)) {
        input->next_child = previous + 1 < end ? previous + 1 : -1;
        input->base = old->base;
        input->first_pass = 1;
        css->computed = &input->base;
        input->style_identity = old->style_identity;
        css_cache_reuse(css, input->style_identity);
        return;
      }
    }
  }
  initial_style(id, node);
}

static int same_css(const StyleInput *a, const StyleInput *b) {
  const CssNode *x = &a->css, *y = &b->css;
  unsigned changed = x->state ^ y->state;
  if ((changed && (css_state_affects_descendants(x, changed) ||
                   css_state_affects_descendants(y, changed))) ||
      memcmp(&a->base, &b->base, sizeof a->base) ||
      x->attribute_count != y->attribute_count || !same_text(x->tag, y->tag) ||
      !same_text(x->id, y->id) || !same_text(x->classes, y->classes) ||
      !same_text(x->inline_style, y->inline_style)) {
    return 0;
  }
  for (size_t i = 0; i < x->attribute_count; i++) {
    if (!same_text(x->attributes[i].name, y->attributes[i].name) ||
        !same_text(x->attributes[i].value, y->attributes[i].value)) {
      return 0;
    }
  }
  return 1;
}

static int same_ancestors(int current, int previous) {
  while (current >= 0 && previous >= 0) {
    if (!same_css(&retained[current], &prior_styles[previous])) {
      return 0;
    }
    current = zx_ui.bundle->node[current].parent;
    previous = prior_nodes[previous].parent;
  }
  return current == previous;
}

static void rebase_node(Node *node, int offset, int styles, int events) {
  node->style_id += styles;
  if (offset) {
    node->arg += offset;
    node->parent += offset;
  }
  if (!events) {
    return;
  }
  int *bindings[] = {&node->event,
                     &node->drag_event,
                     &node->drop_event,
                     &node->input_event,
                     &node->change_event,
                     &node->selection_event,
                     &node->focus_event,
                     &node->focus_within_event,
                     &node->blur_event,
                     &node->blur_within_event,
                     &node->touch_event,
                     &node->responder_event,
                     &node->key_event,
                     &node->document_key_event,
                     &node->outside_event,
                     &node->access_actions,
                     &node->submit_event,
                     &node->toggle_event,
                     &node->cancel_event,
                     &node->dismiss_event,
                     &node->pinch_event,
                     &node->wheel_event,
                     &node->scroll_event,
                     &node->scroll_layout_event,
                     &node->scroll_phase_event,
                     &node->scroll_rules,
                     &node->pointer_yields,
                     &node->layout_event,
                     &node->context_event,
                     &node->pointer_event[0],
                     &node->pointer_event[1],
                     &node->pointer_event[2],
                     &node->pointer_event[3],
                     &node->pointer_event[4],
                     &node->pointer_event[5]};
  for (size_t i = 0; i < sizeof bindings / sizeof *bindings; i++) {
    if (*bindings[i] != EVENT_ENTRY) {
      *bindings[i] += events;
    }
  }
}

/* Keep retained JSX out of the finite event-slot number space. */
static void binding_roots(int keep_prior) {
  ZxValue values[] = {zx_ui.events,    binding_values,
                      region_tokens,   keep_prior ? prior_roots : zx_void(),
                      ref_state,       transition_watch,
                      document_handles};
  size_t count = sizeof values / sizeof *values;
  ZxRoots roots = {zx_ui.runtime->roots, values, count};
  zx_ui.runtime->roots = &roots;
  zx_ui.runtime->retained = zx_array(zx_ui.runtime, values, count);
  zx_ui.runtime->roots = roots.parent;
}

/* Adds to one of the host's own arrays, which no program sees. */
static void append_value(ZxValue array, ZxValue value) {
  zx_array_push(zx_ui.runtime, array, value);
}

/* Whether this build has met REF already. */
static int ref_was_seen(ZxValue ref) {
  if (ref_seen.type != ZX_ARRAY) {
    return 0;
  }
  for (size_t i = 0; i < ref_seen.heap->length; i++) {
    ZxValue prior = ref_seen.heap->items[i];
    if (prior.type == ref.type && prior.heap == ref.heap) {
      return 1;
    }
  }
  return 0;
}

static size_t retain_region_token(ZxValue token) {
  ZxRuntime *runtime = zx_ui.runtime;
  if (region_tokens.type != ZX_ARRAY) {
    region_tokens = zx_array(runtime, NULL, 0);
    binding_roots(0);
  }
  size_t slot = region_tokens.heap->length;
  append_value(region_tokens, token);
  return slot;
}

/* A kept node keeps its reference. Only one whose number changed is told so. */
static void restore_refs(int first, int end, int offset) {
  for (size_t i = 0; i < prior_ref_count; i++) {
    const PriorRef *prior = &prior_refs[i];
    if (prior->node < first || prior->node >= end) {
      continue;
    }
    if (offset) {
      zx_ui_ref_attach(prior->node + offset, prior->ref);
    } else if (!ref_was_seen(prior->ref)) {
      append_value(ref_seen, prior->ref);
    }
  }
}

/* The parts inside a kept one stay known, so that they can be kept alone next time.
 * Only the outermost has a stored layout. */
static void restore_inner(int index, int previous, int styles, int offset,
                          int event_offset) {
  Node *node = &zx_ui.bundle->node[index];
  bundle_layout_cache_free(node->layout_cache);
  node->layout_cache = NULL;
  node->retained_end = 0;
  UiBinding binding = prior_bindings[previous];
  if (binding.scene_slot) {
    binding.scene_slot += event_offset;
  }
  binding.first += event_offset;
  binding.end += event_offset;
  binding.end_node += offset;
  bindings[index] = binding;
  append_value(binding_values, prior_binding_values.heap->items[previous]);
  NativeRegion region = prior_regions[previous];
  if (region.token.type != ZX_ARRAY) {
    return;
  }
  region.end += offset;
  region.style += styles;
  region.first_event += event_offset;
  region.end_event += event_offset;
  region.token_slot = retain_region_token(region.token);
  regions[index] = region;
  region_count++;
  prior_region_index[region_slot(region.token.heap)].index = -1;
}

/* The tables of each element follow the elements: with a room, the Bundle
 * grows them with its own; a scene without one (a test's calloc) has memory
 * for every element, and so do they. */
static void node_room(Bundle *b, int count) {
  app_room(&b->scene, APP_ROOM_NODE, count);
  if (!b->scene.room.grow) {
    zx_ui_tree_fit(BUNDLE_MAX_NODE);
  }
}

/* Live image handles in 2D elements, maps and shader uniforms are resolved
 * again on paint. Only carry them over while their provider is unchanged. */
static int same_provider(const AppImage *image) {
  if (!image->load) {
    return 1;
  }
  const ZxImageProvider *provider =
      zx_image_provider_for(zx_ui.runtime, -image->resource);
  return !prior_age && provider && provider->load == image->load &&
         provider->host == image->source && provider->result == image->result;
}

static int restore_region(ZxValue token, Node *parent, int drawn) {
  const unsigned pointer =
      CSS_HOVER | CSS_ACTIVE | CSS_FOCUS | CSS_FOCUS_VISIBLE | CSS_FOCUS_WITHIN;
  Bundle *b = zx_ui.bundle;
  const int id = parent->arg;
  if (!prior_count) {
    return 0;
  }
  size_t slot = region_slot(token.heap);
  if (!prior_region_index[slot].token || prior_region_index[slot].index < 0) {
    return 0;
  }
  const int old_id = prior_region_index[slot].index;
  const NativeRegion *region = &prior_regions[old_id];
  const int first_style = b->nstyle, offset = id - old_id;
  const int styles = first_style - region->style, end = region->end + offset;
  const size_t first_event = zx_ui.events.heap->length;
  const size_t events = region->end_event - region->first_event;
  const int event_offset = (int)first_event - (int)region->first_event;
  if ((drawn && region->scenes) || region->revision != css_revision() ||
      end > BUNDLE_MAX_NODE || first_style + end - id - 1 > BUNDLE_MAX_STYLE ||
      first_event + events > EVENT_ENTRY) {
    return 0;
  }
  node_room(b, end);
  app_room(&b->scene, APP_ROOM_STYLE, first_style + end - id - 1);
  /* A moving row need not occupy its old preorder slot. A nonzero cache
   * identity proves the same initial selector and inheritance key, including
   * observed sibling positions. Never flatten against a second-pass style.
   * The linked-tree pass still handles structural selectors. */
  const StyleInput *now = &retained[id], *old_input = &prior_styles[old_id];
  int matched = !prior_age && style_count &&
                (now->next_child == old_id + 1 ||
                 (now->first_pass && old_input->first_pass && now->style_identity &&
                  now->style_identity == old_input->style_identity));
  for (int i = old_id + 1; matched && i < region->end; i++) {
    matched = prior_styles[i].first_pass;
  }
  int restyle =
      !matched && (prior_age || css_tree_info_needed() || !same_ancestors(id, old_id));
  for (int i = id + 1; i < end; i++) {
    const Node *node = &prior_nodes[i - offset];
    /* An inner region may already have moved independently. Never transfer
     * its allocations twice. Dynamic textures can also change on a frame. */
    if (transferred[i - offset] || !same_provider(&node->image) ||
        (node->scene3d && !scene3d_images_valid(node->scene3d, same_provider))) {
      return 0;
    }
    if ((node->control_state & pointer) != zx_ui.pointer.state[i] ||
        (restyle &&
         (ui_elements[node->tag].kind == ELEM_INLINE || node->inline_offset)) ||
        (offset && !strncmp(select_string(node, SEM_ID), "ziran-control-", 14))) {
      return 0;
    }
  }
  Node *old = &prior_nodes[old_id];
  char *text = old->text_length ? strdup(old->text) : empty_text;
  if (!text) {
    zx_error("cannot allocate retained element text");
  }
  free(parent->text);
  parent->text = text;
  parent->text_length = old->text_length;
  parent->nkids = old->nkids;
  /* Rebuild canvas draw indices and hit targets, and remeasure live images.
   * Only the nodes and their owned allocations move with these regions. */
  parent->retained_end = region->provider_images || region->scenes ? 0 : end;
  parent->layout_cache = old->layout_cache;
  old->layout_cache = NULL;
  if ((offset || event_offset) &&
      !bundle_layout_cache_rebase(parent->layout_cache, old_id, region->end,
                                  region->first_event, region->end_event, offset,
                                  event_offset)) {
    bundle_layout_cache_free(parent->layout_cache);
    parent->layout_cache = NULL;
  }
  for (int i = id + 1; i < end; i++) {
    int previous = i - offset;
    Node *node = &b->node[i];
    *node = prior_nodes[previous];
    node->x = node->y = node->w = node->h = node->clipped = 0;
    node->scroll = NULL;
    rebase_node(node, offset, styles, event_offset);
    transferred[previous] = 1;
    restore_inner(i, previous, styles, offset, event_offset);
    retained[i] = prior_styles[previous];
    retained[i].first_pass = matched;
    paged_tree |= node->page_artwork;
    zx_ui_ahead_keep(previous, i);

    CssNode *css = &retained[i].css;
    /* Move immutable strings with the retained node into this frame's arena.
       The independently owned control value transfers with the node. */
    node->key = zx_css_copy_text(node->key);
    node->image_url = zx_css_copy_text(node->image_url);
    for (int j = 0; j < node->nsem; j++) {
      SemAttr *attr = &node->sem[j];
      if (attr->type == SEM_STRING && attr->key != SEM_VALUE) {
        attr->str = zx_css_copy_text(attr->str);
      }
    }
    zx_css_copy_node(css);
    css->parent = &retained[node->parent].css;
    if (restyle || matched) {
      css->child_count = css->child_elements = css->type_count = css->type_index = 0;
      css->first_child = css->previous_sibling = css->next_sibling = NULL;
      css->text = NULL;
    }
    if (restyle) {
      initial_style(i, node);
    } else {
      css->computed = &retained[i].base;
      if (matched) {
        css_cache_reuse(css, retained[i].style_identity);
      }
    }
    b->style[node->style_id] = retained[i].base;
  }
  b->nnode = end;
  b->nstyle = first_style + end - id - 1;
  for (size_t i = 0; i < events; i++) {
    append_value(zx_ui.events, prior_events.heap->items[region->first_event + i]);
  }
  /* Preserve dispatch order while moving the region to its new page slot.
   * Start each handler with the scheduling state of a fresh mount. */
  for (size_t j = 0; j < prior_frames.count; j++) {
    const ZxUiFrame *frame = &prior_frames.items[j];
    if (frame->node <= old_id || frame->node >= region->end) {
      continue;
    }
    /* A cached paint list would replay old sources and image owners. */
    parent->retained_end = 0;
    int types = frame->transition_types;
    if (types != EVENT_ENTRY) {
      types += event_offset;
    }
    zx_frames_add_transition(&zx_ui.frames, frame->node + offset,
                             frame->event + event_offset, types, frame->background);
    zx_ui.frames.items[zx_ui.frames.count - 1].tells = frame->tells;
  }
  restore_refs(old_id + 1, region->end, offset);
  prior_region_index[slot].index = -1;
  regions[id] = (NativeRegion){token,
                               region->revision,
                               end,
                               first_style,
                               first_event,
                               first_event + events,
                               retain_region_token(token),
                               region->provider_images,
                               region->scenes};
  region_count++;
  return 1;
}

static int can_retain_region(int id, size_t first_frame, int drawn,
                             int *provider_images, int *scenes) {
  Bundle *b = zx_ui.bundle;
  /* Only an explicit memo can promise stable frame callbacks. */
  for (size_t j = first_frame; j < zx_ui.frames.count; j++) {
    const Node *target = &b->node[zx_ui.frames.items[j].node];
    if (drawn || (target->tag != UI_TAG_img && !scene3d_is_root(target->scene3d))) {
      return 0;
    }
  }
  int canvas_end = 0;
  for (int i = id + 1; i < b->nnode; i++) {
    const Node *n = &b->node[i];
    if (n->scene3d) {
      if (scene3d_is_root(n->scene3d)) {
        canvas_end = bindings[i].end_node;
      }
      if (drawn || i >= canvas_end || !bindings[i].scene_slot) {
        return 0;
      }
      *scenes = 1;
    }
    if (!strcmp(retained[i].css.tag, "label") || n->child || n->dialog_open ||
        n->popover_open || n->placeholder_style || n->option_label || n->option_value ||
        n->range || choice_kind(n) || n->details ||
        !strcmp(retained[i].css.tag, "select")) {
      return 0;
    }
    if (n->image.load) {
      *provider_images = 1;
    }
    if (regions[i].token.type == ZX_ARRAY) {
      *provider_images |= regions[i].provider_images;
      *scenes |= regions[i].scenes;
      if (drawn && *scenes) {
        return 0;
      }
      i = regions[i].end - 1;
    }
  }
  /* Only drawn subtrees have been checked for reactive reads. Preserve the
   * explicit memo contract for service images supplied by a frame handler. */
  return !*provider_images || drawn || first_frame != zx_ui.frames.count;
}

static void build_children(ZxValue element, Node *parent, int depth,
                           const CssNode *css) {
  ZxValue children = zx_ui_get(element, "children");
  ZxValue token = zx_void();
  int drawn = 0;
  if (element.heap->length > 3) {
    token = zx_ui_get(element, "nativeMemo");
    if (token.type != ZX_ARRAY) {
      /* React names what a component drew. Unlike an application that promises that
       * nothing in it changes, it may have drawn something that reads a variable. */
      token = zx_ui_get(element, "drawn");
      drawn = 1;
      if (zx_ui.frames.count &&
          zx_ui.frames.items[zx_ui.frames.count - 1].node == parent->arg) {
        /* Its frame callback may change the children by itself. */
        token = zx_void();
      }
    }
  }
  if (building_bindings || token.type != ZX_ARRAY ||
      (strcmp(css->tag, "div") && (drawn || strcmp(css->tag, "section")))) {
    build(children, parent, depth + 1, css);
    return;
  }
  for (const CssNode *ancestor = css->parent; ancestor; ancestor = ancestor->parent) {
    if (!strcmp(ancestor->tag, "fieldset")) {
      /* A preceding legend can change disabledness inside a memoized subtree. */
      build(children, parent, depth + 1, css);
      return;
    }
  }
  if (restore_region(token, parent, drawn)) {
    return;
  }
  Bundle *b = zx_ui.bundle;
  unsigned long revision = css_revision();
  size_t frame_count = zx_ui.frames.count;
  unsigned long reads = zx_ui_reads;
  int style = b->nstyle;
  size_t first_event = zx_ui.events.heap->length;
  build(children, parent, depth + 1, css);
  int id = parent->arg;
  int provider_images = 0, scenes = 0;
  /* One that a full view cut short is built again, as it may have room then. */
  if (!zx_ui_interrupted() && !b->left_out && revision == css_revision() &&
      b->nstyle - style == b->nnode - id - 1 && (!drawn || reads == zx_ui_reads) &&
      can_retain_region(id, frame_count, drawn, &provider_images, &scenes)) {
    size_t end = zx_ui.events.heap->length;
    /* A drawn part gets a stored layout when it is kept for the first time. */
    parent->retained_end =
        drawn || provider_images || scenes || frame_count != zx_ui.frames.count
            ? 0
            : b->nnode;
    regions[id] = (NativeRegion){token,
                                 revision,
                                 b->nnode,
                                 style,
                                 first_event,
                                 end,
                                 retain_region_token(token),
                                 provider_images,
                                 scenes};
    region_count++;
  }
}

static void append_text(Node *node, const char *part, size_t length) {
  if (!length) {
    return;
  }
  char *text = realloc(node->text, node->text_length + length + 1);
  if (!text) {
    zx_error("out of memory");
  }
  memcpy(text + node->text_length, part, length + 1);
  node->text = text;
  node->text_length += length;
}

/* An option in a list box shows its label, and its text is still its value. */
static void label_option(Node *node) {
  const char *label = select_string(node, SEM_LABEL);
  if (!*label) {
    return;
  }
  if (!ui_node_attribute(node, SEM_VALUE)) {
    char *value = select_option_text(node->text);
    zx_ui_sem(node, SEM_VALUE, zx_utf8(zx_ui.runtime, value));
    free(value);
  }
  node->text_length = 0;
  append_text(node, label, strlen(label));
}

/* A frame may replace the text in a mounted row of immutable, styled spans.
 * Only a matching run list can describe this mount. Structural, event or
 * style changes require normal reconciliation. Validate before changing it. */
static ZxValue run_text(ZxValue run) {
  if (run.type != ZX_OBJECT) {
    return zx_void();
  }
  ZxValue children = zx_ui_get(run, "children");
  if (children.type != ZX_ARRAY || children.heap->length != 1 ||
      !zx_ui_key_is(zx_ui_get(run, "tag"), "span")) {
    return zx_void();
  }
  return children.heap->items[0];
}

static int same_run_style(ZxValue a, ZxValue b) {
  ZxValue p = zx_ui_get(a, "props"), q = zx_ui_get(b, "props");
  if (p.type != ZX_OBJECT || q.type != ZX_OBJECT || p.heap->length != 1 ||
      q.heap->length != 1) {
    return 0;
  }
  ZxValue x = zx_ui_get(p, "style"), y = zx_ui_get(q, "style");
  return x.type == ZX_STRING && y.type == ZX_STRING &&
         x.heap->length == y.heap->length &&
         !memcmp(x.heap->text, y.heap->text, x.heap->length * sizeof *x.heap->text);
}

int zx_ui_text_frame(int index, ZxValue result) {
  Bundle *b = zx_ui.bundle;
  const Node *parent = &b->node[index];
  ZxValue at = zx_ui_get(result, "textRow");
  if (at.type != ZX_NUMBER || !(at.number >= 0 && at.number < parent->nkids) ||
      at.number != (int)at.number || region_tokens.type != ZX_ARRAY) {
    return 0;
  }
  int id = parent->kids[(int)at.number];
  Node *row = &b->node[id];
  NativeRegion *region = &regions[id];
  ZxValue old = zx_ui_get(result, "previousRuns"), runs = zx_ui_get(result, "runs");
  if (old.type != ZX_ARRAY || runs.type != ZX_ARRAY || !row->nkids ||
      row->inline_offset || region->token.type != ZX_ARRAY ||
      region->token.heap != old.heap || region->end != id + 1 + row->nkids ||
      region->first_event != region->end_event ||
      old.heap->length != (size_t)row->nkids || runs.heap->length != old.heap->length) {
    return 0;
  }
  size_t length = 0;
  for (int i = 0; i < row->nkids; i++) {
    const Node *span = &b->node[row->kids[i]];
    ZxValue prev = old.heap->items[i], next = runs.heap->items[i];
    if (span->tag != UI_TAG_span || span->nkids || span->inline_offset != length + 1 ||
        run_text(prev).type != ZX_STRING || run_text(next).type != ZX_STRING ||
        !same_run_style(prev, next)) {
      return 0;
    }
    length += span->text_length;
  }
  if (length != row->text_length) {
    return 0;
  }
  bundle_layout_cache_free(row->layout_cache);
  row->layout_cache = NULL;
  if (row->text != empty_text) {
    free(row->text);
  }
  row->text = NULL;
  row->text_length = 0;
  for (int i = 0; i < row->nkids; i++) {
    Node *span = &b->node[row->kids[i]];
    if (span->text != empty_text) {
      free(span->text);
    }
    span->text = zx_ui_text_value(run_text(runs.heap->items[i]));
    span->text_length = strlen(span->text);
    span->parent_text_offset = row->text_length;
    span->inline_offset = row->text_length + 1;
    append_text(row, span->text, span->text_length);
  }
  if (!row->text) {
    row->text = empty_text;
  }
  zx_set(zx_ui.runtime, region_tokens, zx_number((double)region->token_slot), runs);
  region->token = runs;
  return 1;
}

/* Every element has a style; a text field has a second one for its placeholder. */
static void reserve_style(void) {
  if (zx_ui.bundle->nstyle >= BUNDLE_MAX_STYLE) {
    zx_error("the view has style %d, but at most %d are possible",
             zx_ui.bundle->nstyle + 1, BUNDLE_MAX_STYLE);
  }
  app_room(&zx_ui.bundle->scene, APP_ROOM_STYLE, zx_ui.bundle->nstyle + 1);
}

/* The children of a details element that are built next. Its first summary comes first,
 * wherever it stands. One without a summary gets a title instead, and has UNTITLED
 * content then. */
enum { TAKE_SUMMARY, TAKE_GIVEN, TAKE_NOTHING, SKIP_SUMMARY, CONTENT, UNTITLED };

static void build_details(ZxValue element, Node *node, int depth, const CssNode *css) {
  build_children(element, node, depth, css);
  int given = node->details_part == TAKE_SUMMARY;
  if (given) {
    node->details_part = TAKE_GIVEN;
    ZxValue title = zx_utf8(zx_ui.runtime, "Details");
    ZxRoots roots = {zx_ui.runtime->roots, &title, 1};
    zx_ui.runtime->roots = &roots;
    title = zx_ui_element(zx_ui.runtime, "summary", NULL, 0, &title, 1);
    build(title, node, depth + 1, css);
    zx_ui.runtime->roots = roots.parent;
  }
  if (node->details == DETAILS_OPEN) {
    node->details_part = given ? UNTITLED : SKIP_SUMMARY;
    build_children(element, node, depth, css);
  }
}

static void build_inner(ZxValue *root, Node *parent, int depth,
                        const CssNode *css_parent) {
  if ((building_bindings && binding_invalid) || zx_ui_interrupted() ||
      (parent && parent->details && parent->details_part == TAKE_NOTHING)) {
    return;
  }
  if (building_bindings && parent && parent->details) {
    /* What it shows depends on which summary is the first. */
    binding_invalid = 1;
    return;
  }
  ZxValue producer = *root;
  ZxValue value = *root;
  if (depth > 128) {
    zx_error("UI tree too deep");
  }
  value = zx_ui_evaluate(value);
  if (value.type == ZX_FUNCTION) {
    /* {() => text} is a binding that returns the function of the page. */
    value = zx_ui_evaluate(value);
  }
  *root = value;
  if (value.type == ZX_VOID || value.type == ZX_NULL || value.type == ZX_BOOLEAN) {
    return;
  }
  if (value.type == ZX_ARRAY) {
    BuildPlace place = build_place;
    build_place.group = place.slot;
    for (size_t i = 0; i < value.heap->length; i++) {
      build_place.slot = place_part(place.slot, &i, sizeof i);
      build(value.heap->items[i], parent, depth + 1, css_parent);
    }
    build_place = place;
    return;
  }
  if (value.type != ZX_OBJECT) {
    if (!parent) {
      zx_error("root UI element must be window");
    }
    if (parent->details && parent->details_part < SKIP_SUMMARY) {
      return;
    }
    char *s = zx_ui_text_value(value);
    if (!parent->text) {
      parent->text = s;
      parent->text_length = strlen(s);
    } else {
      append_text(parent, s, strlen(s));
      free(s);
    }
    return;
  }
  ZxValue props = zx_ui_get(value, "props"), tag = zx_ui_get(value, "tag");
  if (props.type != ZX_OBJECT || tag.type != ZX_STRING) {
    zx_error("UI expression returned an ordinary object");
  }
  ZxValue when = zx_ui_evaluate(zx_ui_get(props, "when"));
  if (when.type != ZX_VOID && !zx_truth(when)) {
    return;
  }
  int opener = 0;
  if (parent && parent->details) {
    const int summary = zx_ui_key_is(tag, "summary");
    if (parent->details_part < SKIP_SUMMARY) {
      if (!summary) {
        return;
      }
      opener = parent->details_part == TAKE_GIVEN ? OPENER_GIVEN : OPENER_OWN;
      parent->details_part = TAKE_NOTHING;
    } else if (summary && parent->details_part == SKIP_SUMMARY) {
      parent->details_part = CONTENT;
      return;
    }
  }
  if (zx_ui_key_is(tag, "dialog") &&
      !zx_truth(zx_ui_evaluate(zx_ui_get(props, "open")))) {
    return;
  }
  ZxValue popover = zx_ui_evaluate(zx_ui_get(props, "popover"));
  if (popover.type != ZX_VOID) {
    char *mode = zx_ui_text_value(popover);
    if (strcmp(mode, "manual")) {
      zx_error("controlled popovers require popover=manual");
    }
    free(mode);
    if (!zx_truth(zx_ui_evaluate(zx_ui_get(props, "popoverOpen")))) {
      return;
    }
  }
  if (zx_ui_key_is(tag, "window")) {
    if (building_bindings) {
      binding_invalid = 1;
      return;
    }
    if (parent) {
      zx_error("nested windows are unsupported");
    }
    zx_ui.bundle->has_window = 1;
    ZxValue close = zx_ui_get(props, "onCloseRequest");
    if (close.type != ZX_VOID) {
      if (close.type != ZX_FUNCTION) {
        zx_error("window onCloseRequest requires a function");
      }
      zx_ui.close_event = (int)zx_ui.events.heap->length;
      zx_set(zx_ui.runtime, zx_ui.events, zx_number(zx_ui.close_event), close);
    }
    zx_ui.window_options = (PlatformWindowOptions){.decorated = 1};
    ZxValue icon = zx_ui_evaluate(zx_ui_get(props, "windowIcon"));
    zx_ui.bundle->scene.window_icon = (AppImage){0};
    if (icon.type != ZX_VOID &&
        !zx_ui_image_resource(icon, &zx_ui.bundle->scene.window_icon)) {
      zx_error("windowIcon requires an image handle");
    }
    static const char *const names[] = {"windowClass", "windowRole", "startupId",
                                        "display"};
    char **texts[] = {&zx_ui.window_options.window_class, &zx_ui.window_options.role,
                      &zx_ui.window_options.startup_id, &zx_ui.window_options.display};
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
      ZxValue text = zx_ui_evaluate(zx_ui_get(props, names[i]));
      if (text.type != ZX_VOID) {
        if (text.type != ZX_STRING || !text.heap->length) {
          zx_error("window %s requires a nonempty string", names[i]);
        }
        *texts[i] = zx_to_utf8(zx_ui.runtime, text);
      }
    }
    static const char *const options[] = {"decorated",   "maximized",     "fullscreen",
                                          "alwaysOnTop", "minimized",     "utility",
                                          "maximizable", "severalWindows"};
    int *values[] = {
        &zx_ui.window_options.decorated,   &zx_ui.window_options.maximized,
        &zx_ui.window_options.fullscreen,  &zx_ui.window_options.always_on_top,
        &zx_ui.window_options.minimized,   &zx_ui.window_options.utility,
        &zx_ui.window_options.maximizable, &zx_ui.several_windows};
    for (size_t i = 0; i < sizeof options / sizeof *options; i++) {
      ZxValue option = zx_ui_evaluate(zx_ui_get(props, options[i]));
      if (option.type != ZX_VOID) {
        if (option.type != ZX_BOOLEAN) {
          zx_error("window %s requires a boolean", options[i]);
        }
        *values[i] = option.number != 0;
      }
    }
    zx_ui.bundle->scene.w = zx_ui_numeric(props, "w", DEFAULT_WIDTH);
    zx_ui.bundle->scene.h = zx_ui_numeric(props, "h", DEFAULT_HEIGHT);
    ZxValue background = zx_ui_evaluate(zx_ui_get(props, "bg"));
    zx_ui.bundle->has_background = background.type != ZX_VOID;
    zx_ui.bundle->scene.bg = zx_ui_color(background, 0xffffff);
    ZxValue title = zx_ui_evaluate(zx_ui_get(props, "title"));
    zx_ui.bundle->scene.title =
        title.type == ZX_VOID ? strdup("Ziran") : zx_ui_text_value(title);
    Node root = {.arg = -1};
    compute_document_styles(0);
    build(zx_ui_get(value, "children"), &root, depth + 1, &body_css);
    if (root.text && root.text[strspn(root.text, " \t\n\r\f")]) {
      size_t shown = root.text_length < 60 ? root.text_length : 60;
      while ((root.text[shown] & 0xc0) == 0x80) {
        shown--;
      }
      zx_error("the text \"%.*s\" stands directly in the window; put it in an "
               "element, for example <p>",
               (int)shown, root.text);
    }
    free(root.text);
    return;
  }
  if (!parent) {
    zx_error("root UI element must be window");
  }
  if (building_bindings) {
    const UiElement *staged = &ui_elements[zx_ui_tag(tag)];
    if (staged->kind == ELEM_SCENE3D || staged->kind == ELEM_OBJECT3D) {
      binding_invalid = 1;
      return;
    }
  }
  if (building_bindings &&
      (zx_ui.bundle->nnode >= binding_limit ||
       zx_ui.bundle->nstyle +
               ((zx_ui_key_is(tag, "input") || zx_ui_key_is(tag, "textarea")) ? 2 : 1) >
           binding_style_limit)) {
    binding_invalid = 1;
    return;
  }
  /* Child indices have 16 bits. A view beyond them shows its first elements in document
   * order: nothing after the first one left out, even if it needs less room. A refresh
   * of one binding stays within the elements that it has. */
  if (!building_bindings &&
      (zx_ui.bundle->left_out || zx_ui.bundle->nnode >= BUNDLE_MAX_NODE ||
       zx_ui.bundle->nstyle +
               ((zx_ui_key_is(tag, "input") || zx_ui_key_is(tag, "textarea")) ? 2 : 1) >
           BUNDLE_MAX_STYLE)) {
    bundle_leave_out(zx_ui.bundle);
    return;
  }
  node_room(zx_ui.bundle, zx_ui.bundle->nnode + 1);
  reserve_style();
  int id = zx_ui.bundle->nnode++;
  Node *node = &zx_ui.bundle->node[id];
  memset(node, 0, sizeof *node);
  node->event = node->drag_event = node->drop_event = node->input_event =
      node->change_event = node->selection_event = node->key_event =
          node->document_key_event = node->outside_event = node->cancel_event =
              node->submit_event = node->toggle_event = 0xffff;
  node->arg = id;
  node->parent = parent->arg;
  node->yoga = (unsigned char)zx_truth(zx_ui_get(value, "yoga"));
  node->pinch_event = node->wheel_event = node->context_event = node->focus_event =
      node->blur_event = node->dismiss_event = node->error_event = 0xffff;
  node->scroll_phase_event = node->scroll_rules = node->pointer_yields = EVENT_ENTRY;
  node->scroll_event = node->scroll_layout_event = node->layout_event =
      node->focus_within_event = node->blur_within_event = node->touch_event =
          node->responder_event = EVENT_ENTRY;
  for (int i = 0; i < 6; i++) {
    node->pointer_event[i] = 0xffff;
  }
  node->tag = zx_ui_tag(tag);
  if (node->tag == UI_TAG_html && css_parent == &body_css) {
    begin_page();
    css_parent = NULL;
  }
  bindings[id].scene_slot = 0;
  bindings[id].first = zx_ui.events.heap->length;
  BuildPlace place = bindings[id].place = build_place;
  append_value(binding_values, producer);
  const UiElement *element = &ui_elements[node->tag];
  const char *tag_name = element->name;
  if (element->kind == ELEM_SVG || element->kind == ELEM_SHAPE) {
    zx_ui_svg_properties(node, tag_name, props);
  } else if (element->kind == ELEM_SCENE3D || element->kind == ELEM_OBJECT3D) {
    bindings[id].transform_only = transform_only(tag_name, props);
    zx_ui_scene3d_properties(node, tag_name, props, 0);
    scene_retain(id, value, props);
  }
  node->style_id = zx_ui.bundle->nstyle++;
  ZxValue id_prop = zx_ui_evaluate(zx_ui_get(props, "id"));
  const char *css_id = id_prop.type == ZX_VOID
                           ? ""
                           : zx_css_text(zx_ui.runtime, zx_ui_evaluate(id_prop));
  if (*css_id) {
    ZxValue measure = zx_ui_evaluate(zx_ui_get(props, "data-ziran-measure"));
    if (zx_ui_key_is(measure, "retain")) {
      ui_bounds_probe(&zx_ui.measurements, css_id);
      zx_ui_reads++;
    } else if (zx_ui_key_is(measure, "width")) {
      ZxValue hint = zx_ui_evaluate(zx_ui_get(props, "data-ziran-estimate"));
      if (hint.type == ZX_NUMBER && hint.number >= 0 && hint.number <= INT_MAX &&
          hint.number == (int)hint.number) {
        ui_bounds_width_probe(&zx_ui.measurements, css_id, (int)hint.number);
        zx_ui_reads++;
      }
    }
  }
  node->virtual_gap =
      node->tag == UI_TAG_div && zx_truth(zx_ui_get(props, "data-ziran-virtual-gap"));
  ZxValue key = zx_ui_evaluate(zx_ui_get(props, "key"));
  if (key.type != ZX_VOID && key.type != ZX_NULL) {
    node->key = zx_css_text(zx_ui.runtime, zx_ui_evaluate(key));
    build_place.slot = place_part(~place.group, node->key, strlen(node->key));
  } else if (*css_id) {
    node->key = css_id;
  }
  ZxValue mount = zx_ui_get(value, "mount");
  node->mount = mount.type == ZX_NUMBER ? mount.number : 0;
  ZxValue class_prop = zx_ui_evaluate(zx_ui_get(props, "className"));
  const char *classes = class_prop.type == ZX_VOID
                            ? ""
                            : zx_css_text(zx_ui.runtime, zx_ui_evaluate(class_prop));
  unsigned control_state = zx_ui.pointer.state[id];
  zx_ui_semantics(node, props);
  if ((ui_form_control(node) || node->tag == UI_TAG_dialog || ui_node_web_link(node) ||
       node->tag == UI_TAG_details || opener ||
       ui_node_attribute(node, SEM_TABINDEX)) &&
      id_prop.type == ZX_VOID) {
    name_control(node, value);
  }
  if (node->tag == UI_TAG_details) {
    ZxValue open = zx_ui_evaluate(zx_ui_get(props, "open"));
    int given = open.type != ZX_VOID && open.type != ZX_NULL &&
                (open.type != ZX_BOOLEAN || zx_truth(open));
    ZxValue name = zx_ui_evaluate(zx_ui_get(props, "name"));
    char *group = name.type == ZX_VOID || name.type == ZX_NULL ? strdup("")
                                                               : zx_ui_text_value(name);
    node->details =
        choice_unfold(&zx_ui.choices, select_string(node, SEM_ID), group, given)
            ? DETAILS_OPEN
            : DETAILS_CLOSED;
    free(group);
  } else if (opener) {
    node->opener = (unsigned char)opener;
    zx_ui_sem(node, SEM_ARIA_EXPANDED, zx_boolean(parent->details == DETAILS_OPEN));
  }
  if (range_kind(node)) {
    ZxValue initial = zx_ui_evaluate(zx_ui_get(props, "defaultValue"));
    char *initial_text =
        initial.type == ZX_VOID ? strdup("") : zx_ui_text_value(initial);
    range_prepare(&zx_ui.ranges, node, initial_text,
                  zx_ui_evaluate(zx_ui_get(props, "value")).type != ZX_VOID);
    free(initial_text);
  }
  if (text_field(node) && zx_ui_evaluate(zx_ui_get(props, "value")).type == ZX_VOID) {
    ZxValue initial = zx_ui_evaluate(zx_ui_get(props, "defaultValue"));
    char *initial_text = initial.type == ZX_VOID || initial.type == ZX_NULL
                             ? strdup("")
                             : zx_ui_text_value(initial);
    if (!initial_text) {
      zx_error("out of memory");
    }
    field_prepare(&zx_ui.fields, node, initial_text);
    free(initial_text);
  }
  if (ui_form_control(node) || node->tag == UI_TAG_fieldset) {
    control_state |= ui_node_flag(node, SEM_DISABLED) ? CSS_DISABLED : CSS_ENABLED;
  }
  if (node->tag == UI_TAG_progress && !ui_node_attribute(node, SEM_VALUE)) {
    control_state |= CSS_INDETERMINATE;
  }
  int choice = choice_kind(node);
  if (choice) {
    ZxValue checked = zx_ui_evaluate(zx_ui_get(props, "checked"));
    ZxValue group_prop = zx_ui_evaluate(zx_ui_get(props, "name"));
    char *group =
        group_prop.type == ZX_VOID ? strdup("") : zx_ui_text_value(group_prop);
    int value =
        choice_prepare(&zx_ui.choices, select_string(node, SEM_ID), group, choice == 2,
                       checked.type != ZX_VOID,
                       zx_truth(checked.type == ZX_VOID
                                    ? zx_ui_evaluate(zx_ui_get(props, "defaultChecked"))
                                    : checked));
    free(group);
    int found = 0;
    for (int i = 0; i < node->nsem; i++) {
      if (node->sem[i].key == SEM_CHECKED) {
        node->sem[i].type = SEM_BOOL;
        node->sem[i].int_value = value;
        found = 1;
      }
    }
    if (!found) {
      zx_ui_sem(node, SEM_CHECKED, zx_boolean(value));
    }
    if (value) {
      control_state |= CSS_CHECKED;
    }
    if (choice == 1 && zx_truth(zx_ui_evaluate(zx_ui_get(props, "indeterminate")))) {
      node->indeterminate = 1;
      control_state |= CSS_INDETERMINATE;
    }
  } else if (zx_truth(zx_ui_evaluate(zx_ui_get(props, "checked")))) {
    control_state |= CSS_CHECKED;
  }
  if (node->select_rows || node->select_listed) {
    control_state |= CSS_LISTED;
  }
  node->control_state = control_state;
  char *css_inline = zx_css_inline(zx_ui.runtime, props);
  retained[id].frame = (FrameStyle){0};
  CssNode *css_node = &retained[id].css;
  *css_node =
      (CssNode){.tag = opener == OPENER_GIVEN ? "" : tag_name,
                .id = css_id,
                .classes = classes,
                .parent = css_parent,
                .state = control_state,
                .inline_style = css_inline,
                .child_index = parent->nkids - (parent->details_part == UNTITLED),
                .font_size = ui_elements[node->tag].size};
  css_node->attributes =
      zx_css_attributes(zx_ui.runtime, props, &css_node->attribute_count);
  if (node->details) {
    /* [open] follows what the reader did. */
    zx_css_flag(css_node, "open", node->details == DETAILS_OPEN);
  }
  if (zx_ui_get(props, "data-ziran-scope").type != ZX_VOID) {
    sync_stylesheets();
  }
  if (node->tag == UI_TAG_input || node->tag == UI_TAG_textarea) {
    node->editing = zx_ui.focused_input &&
                    !strcmp(zx_ui.focused_input, select_string(node, SEM_ID));
    reserve_style();
    node->placeholder_style = ++zx_ui.bundle->nstyle;
  }
  node->dialog_open = node->tag == UI_TAG_dialog;
  /* A binding can introduce a class before the final linked pass. Keep a
   * superset until that pass rebuilds the index, including on rollback. */
  if (building_bindings && names_ready) {
    css_names_add(&retained[id].css, &linked_names);
  }
  build_style(id, node);
  zx_ui.bundle->style[node->style_id] = retained[id].base;
  if (node->tag == UI_TAG_img) {
    zx_ui_image_properties(node, props);
  }
  node->popover_open = zx_truth(zx_ui_evaluate(zx_ui_get(props, "popoverOpen")));
  node->popover_persistent =
      zx_truth(zx_ui_evaluate(zx_ui_get(props, "popoverPersistent")));
  if (node->popover_open) {
    if (popover.type == ZX_VOID) {
      zx_error("popoverOpen requires popover=manual");
    }
    node->popover_anchor = zx_ui_text_value(zx_ui_get(props, "popoverAnchor"));
    ZxValue x = zx_ui_evaluate(zx_ui_get(props, "popoverX")),
            y = zx_ui_evaluate(zx_ui_get(props, "popoverY"));
    if (x.type != ZX_VOID || y.type != ZX_VOID) {
      if (x.type != ZX_NUMBER || y.type != ZX_NUMBER || !isfinite(x.number) ||
          !isfinite(y.number) || x.number < INT_MIN || x.number > INT_MAX ||
          y.number < INT_MIN || y.number > INT_MAX) {
        zx_error("popover coordinates require two finite pixel values");
      }
      node->popover_point = 1;
      node->popover_x = (int)x.number;
      node->popover_y = (int)y.number;
    }
    char *placement = zx_ui_text_value(zx_ui_get(props, "popoverPlacement"));
    if (strcmp(placement, "bottom-start") && strcmp(placement, "bottom-end") &&
        strcmp(placement, "top-start") && strcmp(placement, "top-end")) {
      zx_error("invalid popover placement");
    }
    node->popover_end = strstr(placement, "end") != NULL;
    node->popover_above = !strncmp(placement, "top", 3);
    free(placement);
  }
  if (!building_bindings) {
    zx_ui_ref_attach(id, zx_ui_get(props, "ref"));
    ZxValue portal = zx_ui_get(props, "portal");
    if (portal.type != ZX_VOID && portal.type != ZX_NULL) {
      char *target = zx_ui_text_value(portal);
      node->portal_body = !strcmp(target, "body");
      free(target);
    }
    ZxValue transition = zx_ui_evaluate(zx_ui_get(props, "viewTransition"));
    if (transition.type == ZX_OBJECT) {
      ZxRoots roots = {zx_ui.runtime->roots, &transition, 1};
      zx_ui.runtime->roots = &roots;
      ZxValue on_update =
          zx_get(zx_ui.runtime, transition, zx_utf8(zx_ui.runtime, "onUpdate"));
      if (on_update.type == ZX_FUNCTION) {
        ZxValue name =
            zx_get(zx_ui.runtime, transition, zx_utf8(zx_ui.runtime, "name"));
        zx_ui_transition_watch(id, on_update, name);
      }
      zx_ui.runtime->roots = roots.parent;
    }
  }
  zx_ui_bind_events(node, props, id);
  paged_tree |= node->page_artwork;
  bindings[id].end = zx_ui.events.heap->length;
  if (node->select_listed && node->tag == UI_TAG_optgroup) {
    const char *label = select_string(node, SEM_LABEL);
    append_text(node, label, strlen(label));
    node->select_label_length = node->text_length;
  }
  ZxValue input_value = zx_ui_evaluate(zx_ui_get(props, "value"));
  if (node->tag == UI_TAG_input && !range_kind(node)) {
    if (input_value.type == ZX_VOID &&
        !strcasecmp(select_string(node, SEM_TYPE), "submit")) {
      input_value = zx_utf8(zx_ui.runtime, "Submit");
    }
    if (input_value.type == ZX_VOID && text_field(node) &&
        *select_string(node, SEM_VALUE)) {
      input_value = zx_utf8(zx_ui.runtime, select_string(node, SEM_VALUE));
    }
    if (input_value.type != ZX_VOID) {
      build(input_value, node, depth + 1, css_node);
    }
  }
  node->parent_text_offset = parent->text_length;
  parent->nkids++;
  build_place.slot = build_place.group = place_part(build_place.slot, "/", 1);
  if (node->details) {
    build_details(value, node, depth, css_node);
  } else {
    build_children(value, node, depth, css_node);
  }
  build_place = place;
  if (node->tag == UI_TAG_br) {
    append_text(node, TEXT_LINE_BREAK, strlen(TEXT_LINE_BREAK));
  }
  if (!node->text) {
    node->text = empty_text;
  }
  if (node->select_listed && node->tag == UI_TAG_option) {
    label_option(node);
  }
  bindings[id].end_node = zx_ui.bundle->nnode;
  /* Keep the flattened text for labels and record inline byte ranges for paint. */
  const Style *style = css_node->computed;
  int attachment = text_attachment(node, style, css_parent);
  if (attachment == 1 && parent->arg < 0) {
    /* The window has no line of text, so a control directly in it is a block. */
  } else if (attachment == 1) {
    node->inline_object = 1;
    node->inline_offset = parent->text_length + 1;
    append_text(parent, "\xef\xbf\xbc", 3);
  } else if (attachment == 2) {
    node->inline_offset = parent->text_length + 1;
    append_text(parent, node->text, node->text_length);
  }
}

static void build(ZxValue value, Node *parent, int depth, const CssNode *css_parent) {
  ZxValue values[] = {value, value};
  ZxRoots roots = {zx_ui.runtime->roots, values, 2};
  zx_ui.runtime->roots = &roots;
  size_t scope = zx_ui_evaluations_enter();
  build_inner(&values[1], parent, depth, css_parent);
  zx_ui_evaluations_leave(scope);
  zx_ui.runtime->roots = roots.parent;
}

static void dispose_node(Node *node) {
  bundle_layout_cache_free(node->layout_cache);
  svg_dispose(node->svg);
  scene3d_dispose(node->scene3d);
  if (node->text != empty_text) {
    free(node->text);
  }
  /* image_url comes from the CSS text cache inside the storage frame; the
     pool frees it when the frame advances. */
  node->image_url = NULL;
  free(node->option_label);
  free(node->option_value);
  for (size_t i = 0; i < node->select_value_count; i++) {
    free(node->select_values[i]);
  }
  free(node->select_values);
  free(node->range);
  free(node->popover_anchor);
  for (int i = 0; i < node->nsem; i++) {
    if (node->sem[i].type == SEM_STRING && node->sem[i].key == SEM_VALUE) {
      free((void *)node->sem[i].str);
    }
  }
}

static void forget_prior_tree(void) {
  for (int i = 0; i < prior_count; i++) {
    if (transferred[i]) {
      continue;
    }
    free((void *)prior_styles[i].css.inline_style);
    dispose_node(&prior_nodes[i]);
  }
  prior_count = prior_age = 0;
  prior_events = prior_roots = prior_binding_values = zx_void();
  prior_ref_count = 0;
}

/* No row transferred to the current tree. Discard unrelated nodes and
   handlers before keeping the row tokens and their event slots alive. The
   other CSS arena stays untouched until a new memoized window replaces it. */
static void keep_prior_rows(void) {
  if (!prior_age) {
    size_t event = 0;
    for (int i = 0; i < prior_count; i++) {
      const NativeRegion *region = &prior_regions[i];
      /* A canvas can move between consecutive builds. Once unmounted,
       * release its geometry and callbacks instead of aging it as a row. */
      if (region->scenes) {
        prior_region_index[region_slot(region->token.heap)].index = -1;
      } else if (region->token.type == ZX_ARRAY) {
        while (event < region->first_event) {
          prior_events.heap->items[event++] = zx_void();
        }
        event = region->end_event;
        i = region->end - 1;
        continue;
      }
      free((void *)prior_styles[i].css.inline_style);
      dispose_node(&prior_nodes[i]);
      transferred[i] = 1;
    }
    while (event < prior_events.heap->length) {
      prior_events.heap->items[event++] = zx_void();
    }
  }
  prior_age++;
  binding_roots(1);
}

static void save_refs(void) {
  size_t count = ref_state.type == ZX_ARRAY ? ref_state.heap->length : 0;
  if (count > prior_ref_capacity) {
    prior_ref_capacity = count + count / 4;
    free(prior_refs);
    prior_refs = malloc(prior_ref_capacity * sizeof *prior_refs);
    if (!prior_refs) {
      zx_error("cannot retain references");
    }
  }
  prior_ref_count = 0;
  for (size_t i = 0; i < count; i++) {
    ZxValue entry = ref_state.heap->items[i];
    ZxValue node = zx_ui_get(entry, "node");
    if (node.type == ZX_NUMBER && node.number >= 0) {
      prior_refs[prior_ref_count++] =
          (PriorRef){(int)node.number, zx_ui_get(entry, "ref")};
    }
  }
}

/* Paged trees without retained regions can only reuse a style by walking
 * the previous tree from a matching root. */
static int reusable_root(const Bundle *b) {
  for (int i = 0; i < b->nrootkids; i++) {
    if (retained[b->rootkids[i]].first_pass) {
      return 1;
    }
  }
  return 0;
}

static void save_styles(size_t count) {
  if (count > prior_style_capacity) {
    free(prior_styles);
    prior_style_capacity = count + count / 4;
    prior_styles = malloc(prior_style_capacity * sizeof *prior_styles);
    if (!prior_styles) {
      zx_error("cannot retain UI styles");
    }
  }
  memcpy(prior_styles, retained, count * sizeof *prior_styles);
}

static void save_prior_tree(void) {
  Bundle *b = zx_ui.bundle;
  const size_t count = (size_t)b->nnode;
  if (count > prior_capacity) {
    free(prior_nodes);
    free(prior_regions);
    free(prior_region_index);
    prior_capacity = count + count / 4;
    for (region_slots = 16; region_slots < 2 * prior_capacity; region_slots *= 2) {
    }
    prior_nodes = malloc(prior_capacity * sizeof *prior_nodes);
    prior_regions = malloc(prior_capacity * sizeof *prior_regions);
    prior_region_index = malloc(region_slots * sizeof *prior_region_index);
    free(prior_bindings);
    prior_bindings = malloc(prior_capacity * sizeof *prior_bindings);
    if (!prior_nodes || !prior_regions || !prior_region_index || !prior_bindings) {
      zx_error("cannot retain native regions");
    }
  }
  if (count) {
    memset(transferred, 0, count);
    memcpy(prior_nodes, b->node, count * sizeof *prior_nodes);
    memcpy(prior_regions, regions, count * sizeof *prior_regions);
    memcpy(prior_bindings, bindings, count * sizeof *prior_bindings);
    memset(prior_region_index, 0, region_slots * sizeof *prior_region_index);
  }
  prior_binding_values = binding_values;
  if (zx_ui.frames.count > prior_frames.capacity) {
    zx_frames_dispose(&prior_frames);
    prior_frames.items = malloc(zx_ui.frames.count * sizeof *prior_frames.items);
    if (!prior_frames.items) {
      zx_error("cannot retain frame callbacks");
    }
    prior_frames.capacity = zx_ui.frames.count;
  }
  prior_frames.count = zx_ui.frames.count;
  if (prior_frames.count) {
    memcpy(prior_frames.items, zx_ui.frames.items,
           prior_frames.count * sizeof *prior_frames.items);
  }
  save_refs();
  for (int i = 0; i < b->nnode; i++) {
    if (prior_regions[i].token.type != ZX_ARRAY) {
      continue;
    }
    ZxHeap *token = prior_regions[i].token.heap;
    size_t slot = region_slot(token);
    prior_region_index[slot].index = prior_region_index[slot].token ? -1 : i;
    prior_region_index[slot].token = token;
  }
  prior_events = zx_ui.events;
  prior_roots = zx_ui.runtime->retained;
  prior_count = b->nnode;
}

static void clear_tree(int keep) {
  Bundle *b = zx_ui.bundle;
  for (int i = 0; i < b->nlines; i++) {
    free(b->linepool[i]);
  }
  for (int i = 0; i < b->nnode; i++) {
    if (!keep) {
      if (!style_count) {
        free((void *)retained[i].css.inline_style);
      }
      dispose_node(&b->node[i]);
    }
    memset(&retained[i].css, 0, sizeof retained[i].css);
  }
  if (region_count) {
    memset(regions, 0, (size_t)b->nnode * sizeof *regions);
    region_count = 0;
  }
  App *scene = &b->scene;
  PlatformWindowOptions *window = &zx_ui.window_options;
  free(window->window_class);
  free(window->role);
  free(window->startup_id);
  free(window->display);
  window->window_class = window->role = window->startup_id = window->display = NULL;
  free(scene->title);
  scene->title = NULL;
  scene->w = scene->h = scene->cursor = scene->nfontstacks = 0;
  scene->bg = 0;
  scene->editor = (AppEditor){0};
  scene->scroll_dy = 0;
  scene->scrollport = (AppScrollPaint){0};
  app_clear_paint(scene);
  /* Font IDs in cached computed styles remain valid for the UI lifetime. */
  b->has_window = b->modal_root = b->overlay_root = 0;
  b->nnode = b->nrootkids = b->nstyle = b->nlines = 0;
  b->left_before = b->left_out != 0;
  b->left_out = 0;
  body_css.first_child = NULL;
  body_css.child_elements = body_css.child_count = 0;
  if (!b->nfontstacks) {
    b->nfontstacks = 1;
  }
}

/* ---- Host element handles: refs, lookups, transitions, image errors ---- */

static ZxValue handle_focus(ZxRuntime *r, ZxValue self, const ZxValue *args,
                            size_t count) {
  (void)r;
  (void)args;
  (void)count;
  Bundle *b = zx_ui.bundle;
  int id = (int)self.heap->items[0].number;
  if (!b || id < 0 || id >= b->nnode) {
    return zx_void();
  }
  const Node *node = &b->node[id];
  ui_dialog_focus(&zx_ui.dialogs, b, id, zx_ui.dialogs.keys);
  if (node->tag == UI_TAG_textarea ||
      (node->tag == UI_TAG_input && !choice_kind(node) && !range_kind(node))) {
    zx_ui_input_focus(id);
  } else {
    zx_ui_input_focus(-1);
  }
  zx_ui_update();
  return zx_void();
}

static const char *attribute_text(const Node *node, int key) {
  const SemAttr *a = ui_node_attribute(node, key);
  return a && a->type == SEM_STRING ? a->str : NULL;
}

/* One fresh handle per element per build. The guest may hold older handles
 * across a rebuild; id stays valid while value and focus follow the node. */
static ZxValue element_handle(int id) {
  ZxRuntime *r = zx_ui.runtime;
  const Node *node = &zx_ui.bundle->node[id];
  const char *name = attribute_text(node, SEM_ID);
  /* Text fields publish their live value through the field store; the input
   * being edited carries the newest text in the native editor. Other
   * elements expose their text content. */
  const char *value = NULL;
  if (text_field(node)) {
    if (zx_ui_input_node() == node && zx_ui.editor.value) {
      value = zx_ui.editor.value;
    } else {
      value = attribute_text(node, SEM_VALUE);
    }
  }
  if (!value) {
    value = node->text;
  }
  ZxValue capture[] = {zx_number(id)};
  ZxValue keys[] = {zx_utf8(r, "id"), zx_utf8(r, "value"), zx_utf8(r, "focus")};
  ZxValue values[] = {zx_utf8(r, name ? name : ""), zx_utf8(r, value ? value : ""),
                      zx_native_closure(r, handle_focus, capture, 1)};
  return zx_object(r, keys, values, 3);
}

#include "document_handles.h"

static ZxValue ref_entry(ZxRuntime *r, ZxValue ref) {
  if (ref_state.type != ZX_ARRAY) {
    ref_state = zx_array(r, NULL, 0);
    binding_roots(0);
  }
  for (size_t i = 0; i < ref_state.heap->length; i++) {
    ZxValue held = zx_get(r, ref_state.heap->items[i], zx_utf8(r, "ref"));
    if (held.type == ref.type && held.heap == ref.heap) {
      return ref_state.heap->items[i];
    }
  }
  ZxValue keys[] = {zx_utf8(r, "ref"),  zx_utf8(r, "cleanup"), zx_utf8(r, "handle"),
                    zx_utf8(r, "node"), zx_utf8(r, "key"),     zx_utf8(r, "mounted")};
  ZxValue values[] = {ref,           zx_void(),     zx_void(),
                      zx_number(-1), zx_number(-1), zx_boolean(0)};
  ZxValue entry = zx_object(r, keys, values, 6);
  zx_set(r, ref_state, zx_number((double)ref_state.heap->length), entry);
  return entry;
}

void zx_ui_refs_begin(void) {
  ZxRuntime *r = zx_ui.runtime;
  if (!r || building_bindings) {
    return;
  }
  ref_seen = zx_array(r, NULL, 0);
  transition_watch = zx_array(r, NULL, 0);
}

/* A ref whose element this pass dropped detaches now: React commits run
 * before the next event dispatch, so later handlers see the cleared ref. */
/* Ref handles are snapshots; a text field's live text moves under them as
 * the native editor takes edits between rebuilds. Refresh mounted object-ref
 * snapshots, optionally only one node's, so reads between rebuilds see the
 * newest value. */
void zx_ui_refs_refresh(int id) {
  ZxRuntime *r = zx_ui.runtime;
  if (!r || building_bindings || ref_state.type != ZX_ARRAY) {
    return;
  }
  for (size_t i = 0; i < ref_state.heap->length; i++) {
    ZxValue entry = ref_state.heap->items[i];
    ZxValue ref = zx_get(r, entry, zx_utf8(r, "ref"));
    if (ref.type != ZX_OBJECT) {
      continue;
    }
    ZxValue node_id = zx_get(r, entry, zx_utf8(r, "node"));
    if (node_id.type != ZX_NUMBER || node_id.number < 0 ||
        (id >= 0 && node_id.number != id)) {
      continue;
    }
    ZxValue stored = zx_get(r, entry, zx_utf8(r, "handle"));
    if (stored.type != ZX_OBJECT) {
      continue;
    }
    ZxValue fresh = element_handle((int)node_id.number);
    zx_set(r, stored, zx_utf8(r, "id"), zx_get(r, fresh, zx_utf8(r, "id")));
    zx_set(r, stored, zx_utf8(r, "value"), zx_get(r, fresh, zx_utf8(r, "value")));
  }
}

/* A ref whose element this pass dropped detaches now: React commits run
 * before the next event dispatch, so later handlers see the cleared ref. */
void zx_ui_refs_end(void) {
  ZxRuntime *r = zx_ui.runtime;
  if (!r || building_bindings || ref_state.type != ZX_ARRAY) {
    return;
  }
  for (size_t i = ref_state.heap->length; i-- > 0;) {
    ZxValue entry = ref_state.heap->items[i];
    ZxValue ref = zx_get(r, entry, zx_utf8(r, "ref"));
    if (ref_was_seen(ref)) {
      continue;
    }
    if (ref.type == ZX_OBJECT) {
      zx_set(r, ref, zx_utf8(r, "current"), zx_null());
    } else if (ref.type == ZX_FUNCTION) {
      ZxValue cleanup = zx_get(r, entry, zx_utf8(r, "cleanup"));
      if (cleanup.type == ZX_FUNCTION) {
        zx_call(r, cleanup, NULL, 0);
      } else {
        ZxValue none = zx_null();
        zx_call(r, ref, &none, 1);
      }
    }
    memmove(ref_state.heap->items + i, ref_state.heap->items + i + 1,
            (ref_state.heap->length - i - 1) * sizeof *ref_state.heap->items);
    ref_state.heap->length--;
  }
}

void zx_ui_ref_attach(int id, ZxValue ref) {
  ZxRuntime *r = zx_ui.runtime;
  if (building_bindings) {
    return;
  }
  if (ref.type != ZX_OBJECT && ref.type != ZX_FUNCTION) {
    if (ref.type != ZX_VOID && ref.type != ZX_NULL) {
      zx_error("ref requires an object or a function");
    }
    return;
  }
  ZxValue guard[] = {ref, zx_void()};
  ZxRoots roots = {r->roots, guard, 2};
  r->roots = &roots;
  if (ref_seen.type != ZX_ARRAY) {
    ref_seen = zx_array(r, NULL, 0);
  }
  if (!ref_was_seen(ref)) {
    zx_set(r, ref_seen, zx_number((double)ref_seen.heap->length), ref);
  }
  ZxValue entry = ref_entry(r, ref);
  ZxValue handle = element_handle(id);
  guard[1] = handle;
  zx_set(r, entry, zx_utf8(r, "handle"), handle);
  /* Node ids survive keyed replacement (the builder reuses the slot), so the
   * entry also carries the element key: a different key on the same node
   * means the old element was replaced. */
  const char *key_text = zx_ui.bundle->node[id].key;
  if (ref.type == ZX_OBJECT) {
    zx_set(r, ref, zx_utf8(r, "current"), handle);
    zx_set(r, entry, zx_utf8(r, "mounted"), zx_boolean(1));
  } else {
    int mounted = zx_truth(zx_get(r, entry, zx_utf8(r, "mounted")));
    ZxValue prior_node = zx_get(r, entry, zx_utf8(r, "node"));
    /* Key internees reuse arena slots across builds, so compare the key's
     * text rather than its pointer. */
    int same_key = 0;
    ZxValue prior_key = zx_get(r, entry, zx_utf8(r, "key"));
    if (prior_key.type == ZX_STRING && key_text) {
      char *prior = zx_to_utf8(r, prior_key);
      same_key = prior && !strcmp(prior, key_text);
      free(prior);
    } else {
      same_key = prior_key.type != ZX_STRING && !key_text;
    }
    int replaced = mounted && (prior_node.type != ZX_NUMBER ||
                               prior_node.number != id || !same_key);
    if (replaced) {
      /* The keyed element this ref mounted is gone; a different node now
       * carries the same callback, so the old cleanup runs first. */
      ZxValue cleanup = zx_get(r, entry, zx_utf8(r, "cleanup"));
      if (cleanup.type == ZX_FUNCTION) {
        zx_call(r, cleanup, NULL, 0);
      } else {
        ZxValue none = zx_null();
        zx_call(r, ref, &none, 1);
      }
    }
    if (!mounted || replaced) {
      ZxValue result = zx_call(r, ref, &handle, 1);
      zx_set(r, entry, zx_utf8(r, "cleanup"),
             result.type == ZX_FUNCTION ? result : zx_void());
      zx_set(r, entry, zx_utf8(r, "mounted"), zx_boolean(1));
    }
  }
  zx_set(r, entry, zx_utf8(r, "node"), zx_number(id));
  zx_set(r, entry, zx_utf8(r, "key"), key_text ? zx_utf8(r, key_text) : zx_void());
  r->roots = roots.parent;
}

void zx_ui_transition_watch(int id, ZxValue handler, ZxValue name) {
  ZxRuntime *r = zx_ui.runtime;
  if (building_bindings || handler.type != ZX_FUNCTION) {
    return;
  }
  zx_ui_reads++;
  if (transition_watch.type != ZX_ARRAY) {
    transition_watch = zx_array(r, NULL, 0);
    binding_roots(0);
  }
  ZxValue keys[] = {zx_utf8(r, "node"), zx_utf8(r, "handler"), zx_utf8(r, "name")};
  ZxValue values[] = {zx_number(id), handler,
                      name.type == ZX_STRING ? name : zx_void()};
  ZxValue entry = zx_object(r, keys, values, 3);
  zx_set(r, transition_watch, zx_number((double)transition_watch.heap->length), entry);
}

static uint64_t mix(uint64_t hash, const char *text) {
  for (; text && *text; text++) {
    hash = (hash ^ (unsigned char)*text) * 0x100000001b3u;
  }
  return (hash ^ 0x100) * 0x100000001b3u;
}

/* What a named view shows: its elements with their attributes and texts. */
static uint64_t view_content(int index, uint64_t hash) {
  const Node *node = &zx_ui.bundle->node[index];
  const CssNode *css = zx_ui_css_node(index);
  hash = mix((hash ^ (uint64_t)node->tag) * 0x100000001b3u, node->text);
  for (size_t i = 0; css && i < css->attribute_count; i++) {
    hash = mix(mix(hash, css->attributes[i].name), css->attributes[i].value);
  }
  for (int i = 0; i < node->nkids; i++) {
    hash = view_content(node->kids[i], hash);
  }
  return mix(hash, "/");
}

/* The named views before a transition, in their order. */
static struct {
  char *name;
  uint64_t content;
} *before_views;

static size_t before_count;

static void before_clear(void) {
  for (size_t i = 0; i < before_count; i++) {
    free(before_views[i].name);
  }
  free(before_views);
  before_views = NULL;
  before_count = 0;
}

void zx_ui_view_transition_begin(ZxValue types) {
  ZxRuntime *r = zx_ui.runtime;
  before_clear();
  if (types.type != ZX_ARRAY || !types.heap->length ||
      transition_watch.type != ZX_ARRAY || !transition_watch.heap->length) {
    return;
  }
  size_t count = transition_watch.heap->length;
  before_views = calloc(count, sizeof *before_views);
  if (!before_views) {
    zx_error("out of memory");
  }
  for (; before_count < count; before_count++) {
    ZxValue entry = transition_watch.heap->items[before_count];
    int id = (int)zx_get(r, entry, zx_utf8(r, "node")).number;
    before_views[before_count].name =
        zx_ui_text_value(zx_get(r, entry, zx_utf8(r, "name")));
    before_views[before_count].content = view_content(id, 0xcbf29ce484222325u);
  }
}

/* A view that appears in the transition is not an update of it. */
static int view_updated(int id, ZxValue name) {
  char *text = zx_ui_text_value(name);
  int updated = 0;
  for (size_t i = 0; i < before_count; i++) {
    if (!strcmp(before_views[i].name, text)) {
      updated = before_views[i].content != view_content(id, 0xcbf29ce484222325u);
      break;
    }
  }
  free(text);
  return updated;
}

/* View transitions report the frame's collected types to the onUpdate
 * handlers of the named views that changed. */
int zx_ui_view_transition_end(ZxValue types) {
  ZxRuntime *r = zx_ui.runtime;
  if (types.type != ZX_ARRAY || !types.heap->length ||
      transition_watch.type != ZX_ARRAY) {
    return 0;
  }
  ZxValue guard[] = {types};
  ZxRoots roots = {r->roots, guard, 1};
  r->roots = &roots;
  int called = 0;
  for (size_t i = 0; i < transition_watch.heap->length; i++) {
    ZxValue entry = transition_watch.heap->items[i];
    ZxValue handler = zx_get(r, entry, zx_utf8(r, "handler"));
    ZxValue name = zx_get(r, entry, zx_utf8(r, "name"));
    if (!view_updated((int)zx_get(r, entry, zx_utf8(r, "node")).number, name)) {
      continue;
    }
    ZxValue key = zx_utf8(r, "name");
    ZxValue args[] = {zx_object(r, &key, &name, 1), types};
    zx_call(r, handler, args, 2);
    called = 1;
  }
  before_clear();
  r->roots = roots.parent;
  return called;
}

/* The last completed tree's ids, kept while the next tree builds: document
 * queries made mid-render resolve against the previous frame, as they would
 * against a live DOM. */
static struct LookupSnapshot {
  char **ids;
  char **values;
  size_t count;
} lookup_names;

/* A snapshot handle cannot focus: its element belongs to the previous frame
 * and the walk-time lookup handles anything still mounted. */
static ZxValue snapshot_focus(ZxRuntime *r, ZxValue self, const ZxValue *args,
                              size_t count) {
  (void)r;
  (void)self;
  (void)args;
  (void)count;
  return zx_void();
}

static void lookup_snapshot(void) {
  for (size_t i = 0; i < lookup_names.count; i++) {
    free(lookup_names.ids[i]);
    free(lookup_names.values[i]);
  }
  free(lookup_names.ids);
  free(lookup_names.values);
  lookup_names.ids = lookup_names.values = NULL;
  lookup_names.count = 0;
  Bundle *b = zx_ui.bundle;
  if (!b || !b->nnode) {
    return;
  }
  size_t count = 0;
  for (int i = 0; i < b->nnode; i++) {
    if (attribute_text(&b->node[i], SEM_ID)) {
      count++;
    }
  }
  if (!count) {
    return;
  }
  char **ids = malloc(count * sizeof *ids);
  char **values = malloc(count * sizeof *values);
  if (!ids || !values) {
    free(ids);
    free(values);
    zx_error("out of memory");
  }
  size_t kept = 0;
  for (int i = 0; i < b->nnode; i++) {
    const Node *node = &b->node[i];
    const char *id = attribute_text(node, SEM_ID);
    if (!id) {
      continue;
    }
    const char *value = text_field(node) ? attribute_text(node, SEM_VALUE) : NULL;
    if (!value) {
      value = node->text;
    }
    ids[kept] = strdup(id);
    values[kept] = strdup(value ? value : "");
    if (!ids[kept] || !values[kept]) {
      zx_error("out of memory");
    }
    kept++;
  }
  lookup_names.ids = ids;
  lookup_names.values = values;
  lookup_names.count = kept;
}

/* document.querySelector resolves ids; class and compound selectors have no
 * host representation and return null, like a missing element. */
ZxValue zx_ui_lookup_element(ZxRuntime *r, const char *query, int by_id) {
  (void)r;
  Bundle *b = zx_ui.bundle;
  if (!b || !query) {
    return zx_null();
  }
  const char *want = query;
  if (!by_id && *query == '#') {
    want = query + 1;
  } else if (!by_id && (!*query || strcspn(query, "[.> :#") != strlen(query))) {
    return zx_null();
  }
  if (!*want) {
    return zx_null();
  }
  for (int i = 0; i < b->nnode; i++) {
    const char *id = attribute_text(&b->node[i], SEM_ID);
    if (id && !strcmp(id, want)) {
      return document_handle(i);
    }
  }
  /* Renders run mid-walk, before their own nodes exist; resolve against the
   * previous frame, as a query would against a live DOM. */
  for (size_t i = 0; i < lookup_names.count; i++) {
    if (!strcmp(lookup_names.ids[i], want)) {
      ZxRuntime *r = zx_ui.runtime;
      ZxValue keys[] = {zx_utf8(r, "id"), zx_utf8(r, "value"), zx_utf8(r, "focus")};
      ZxValue values[] = {zx_utf8(r, lookup_names.ids[i]),
                          zx_utf8(r, lookup_names.values[i]),
                          zx_native_closure(r, snapshot_focus, NULL, 0)};
      return zx_object(r, keys, values, 3);
    }
  }
  /* A miss during a build usually means the queried element appears later
   * in this same walk. Registering it as a bounds read makes the next
   * commit schedule the rebuild that lets the render see it, the way a
   * popper resolves an anchor that mounts in the same pass. */
  if (building_tree) {
    UiBox box;
    ui_bounds_read(&zx_ui.measurements, want, &box);
  }
  return zx_null();
}

void zx_ui_dispatch_image_errors(void) {
  Bundle *b = zx_ui.bundle;
  ZxRuntime *r = zx_ui.runtime;
  if (!b || !r) {
    return;
  }
  for (int i = 0; i < b->nnode; i++) {
    Node *node = &b->node[i];
    if (!node->image_failed || node->error_event == 0xffff || !ui_node_rendered(b, i)) {
      continue;
    }
    const char *id = attribute_text(node, SEM_ID);
    const char *url = node->image_url ? node->image_url : "";
    size_t length = strlen(id ? id : "") + strlen(url) + 2;
    char *key = malloc(length);
    if (!key) {
      zx_error("out of memory");
    }
    snprintf(key, length, "%s\x1f%s", id ? id : "", url);
    int fired = 0;
    for (size_t j = 0; j < error_fired_count && !fired; j++) {
      fired = !strcmp(error_fired[j], key);
    }
    if (fired) {
      free(key);
      continue;
    }
    if (error_fired_count == error_fired_capacity) {
      size_t capacity = error_fired_capacity ? error_fired_capacity * 2 : 8;
      char **kept = realloc(error_fired, capacity * sizeof *kept);
      if (!kept) {
        zx_error("out of memory");
      }
      error_fired = kept;
      error_fired_capacity = capacity;
    }
    error_fired[error_fired_count++] = key;
    ZxValue keys[] = {zx_utf8(r, "type")};
    ZxValue values[] = {zx_utf8(r, "error")};
    ZxValue payload = zx_object(r, keys, values, 1);
    ZxRoots roots = {r->roots, &payload, 1};
    r->roots = &roots;
    zx_call(r, zx_ui.events.heap->items[node->error_event], &payload, 1);
    r->roots = roots.parent;
    /* The handler may have set state; this refresh cannot re-render, so the
     * next frame must rebuild before the host idles. */
    zx_ui.refresh_pending = 1;
  }
}

void zx_ui_tree_fit(int count) {
  if (!retained) {
    StyleInput *styles = zx_ui_reserve(BUNDLE_MAX_NODE * sizeof *retained);
    UiBinding *binds = zx_ui_reserve(BUNDLE_MAX_NODE * sizeof *bindings);
    NativeRegion *native = zx_ui_reserve(BUNDLE_MAX_NODE * sizeof *regions);
    if (!styles || !binds || !native) {
      bundle_fatal("out of memory");
    }
    retained = styles;
    bindings = binds;
    regions = native;
  }
  if (count <= tree_ready) {
    return;
  }
  int from = tree_ready;
  if (!zx_ui_commit(&retained[from], &retained[count]) ||
      !zx_ui_commit(&bindings[from], &bindings[count]) ||
      !zx_ui_commit(&regions[from], &regions[count])) {
    bundle_fatal("out of memory");
  }
  tree_ready = count;
}

static struct FramePosition {
  char *id;
  float x, y;
} *positions;

static size_t position_capacity;

/* A tree may be cleared between frames. Only closing its window releases the
 * reserved tables, since the bundle keeps its committed counts until then. */
void zx_ui_tree_release(void) {
  zx_ui_release(retained, BUNDLE_MAX_NODE * sizeof *retained);
  zx_ui_release(bindings, BUNDLE_MAX_NODE * sizeof *bindings);
  zx_ui_release(regions, BUNDLE_MAX_NODE * sizeof *regions);
  retained = NULL;
  bindings = NULL;
  regions = NULL;
  tree_ready = 0;
  free(positions);
  positions = NULL;
  position_capacity = 0;
}

void zx_ui_tree_clear(void) {
  free(document_css);
  document_css = NULL;
  forget_prior_tree();
  zx_frames_dispose(&prior_frames);
  free(prior_nodes);
  free(prior_styles);
  free(prior_bindings);
  prior_bindings = NULL;
  free(prior_regions);
  free(prior_region_index);
  prior_nodes = NULL;
  prior_styles = NULL;
  prior_style_capacity = style_count = paged_tree = 0;
  prior_regions = NULL;
  prior_region_index = NULL;
  prior_capacity = region_slots = 0;
  clear_tree(0);
  html_style = (Style){0};
  body_style = (Style){0};
  html_css.tag = "html";
  body_css.tag = "body";
  if (tree_ready) {
    memset(bindings, 0, (size_t)tree_ready * sizeof *bindings);
  }
  binding_values = zx_void();
  free(binding_backup);
  binding_backup = NULL;
  binding_capacity = 0;
  ref_state = ref_seen = transition_watch = document_handles = zx_void();
  for (size_t i = 0; i < error_fired_count; i++) {
    free(error_fired[i]);
  }
  free(error_fired);
  error_fired = NULL;
  error_fired_count = error_fired_capacity = 0;
}

/* Count each canonical tag within one sibling list for :nth-of-type and
 * :nth-last-of-type. No sibling walk or per-node scratch space is needed. */
static void sibling_info(const Bundle *b, const uint16_t *kids, int count) {
  unsigned short totals[UI_TAG_LIMIT] = {0};
  if (count && b->node[kids[0]].opener == OPENER_GIVEN) {
    kids++;
    count--;
  }
  for (int i = 0; i < count; i++) {
    const Node *node = &b->node[kids[i]];
    CssNode *css = &retained[kids[i]].css;
    const int given = node->nkids && b->node[node->kids[0]].opener == OPENER_GIVEN;
    css->child_elements = node->nkids - given;
    css->child_count = count;
    css->text = node->text;
    css->previous_sibling = i ? &retained[kids[i - 1]].css : NULL;
    css->next_sibling = i + 1 < count ? &retained[kids[i + 1]].css : NULL;
    css->first_child = css->child_elements ? &retained[node->kids[given]].css : NULL;
    css->type_index = totals[node->tag]++;
  }
  for (int i = 0; i < count; i++) {
    retained[kids[i]].css.type_count = totals[b->node[kids[i]].tag];
  }
}

/* The names in this document and in the one before, whose rows it may keep. */
static CssNames document_names(const Bundle *b) {
  CssNames now = {0}, both;
  css_names_add(&html_css, &now);
  css_names_add(&body_css, &now);
  for (int i = 0; i < b->nnode; i++) {
    css_names_add(&retained[i].css, &now);
  }
  for (size_t i = 0; i < sizeof now.bits / sizeof *now.bits; i++) {
    both.bits[i] = now.bits[i] | linked_names.bits[i];
  }
  linked_names = now;
  names_ready = 1;
  return both;
}

static void link_siblings(Bundle *b) {
  sibling_info(b, b->rootkids, b->nrootkids);
  for (int i = 0; i < b->nnode; i++) {
    const Node *node = &b->node[i];
    if (node->nkids) {
      sibling_info(b, node->kids, node->nkids);
    }
  }
}

/* The structural filter reads only tree links, tag, id and classes. A binding
 * batch preserving those can reuse the candidate set. Always match candidates
 * again, including relatives outside the batch, for state and attribute edits. */
static uint16_t structural_order[BUNDLE_MAX_NODE];
static int structural_count;

static void finish_tree_styles(Bundle *b, int restyle_all, int reuse_candidates,
                               int linked) {
  if (!linked || restyle_all) {
    link_siblings(b);
  }
  /* The first pass already styled unrelated branches. Descendants of a
   * possible target still need inheritance and custom properties. */
  css_cache_tree(1);
  body_css.first_child = b->nrootkids ? &retained[b->rootkids[0]].css : NULL;
  body_css.child_elements = b->nrootkids;
  body_css.child_count = b->nrootkids;
  static int root_affected;
  if (!reuse_candidates) {
    structural_count = 0;
    CssNames names = document_names(b);
    root_affected = restyle_all || css_structural_target(&html_css, &names) ||
                    css_structural_target(&body_css, &names);
    for (int i = 0; i < b->nnode; i++) {
      int parent = b->node[i].parent;
      structural_candidate[i] = root_affected ||
                                (parent >= 0 && structural_candidate[parent]) ||
                                css_structural_target(&retained[i].css, &names);
      if (structural_candidate[i]) {
        structural_order[structural_count++] = (uint16_t)i;
      }
    }
  }
  css_relation_names(&linked_names);
  if (root_affected) {
    compute_document_styles(1);
  }
  for (int j = 0; j < structural_count; j++) {
    int i = structural_order[j];
    apply_style(i);
    b->style[b->node[i].style_id] = retained[i].base;
  }
  css_cache_tree(0);
}

/* Whether what is inside an element has no part in the direction that the text around
 * it gives. */
static int own_direction(int index) {
  const CssNode *node = &retained[index].css;
  const int tag = zx_ui.bundle->node[index].tag;
  const char *value = css_node_attribute(node, "dir");
  return tag == UI_TAG_bdi || tag == UI_TAG_textarea || tag == UI_TAG_script ||
         tag == UI_TAG_style ||
         (value && (!strcasecmp(value, "ltr") || !strcasecmp(value, "rtl") ||
                    !strcasecmp(value, "auto")));
}

/* The direction of the first letter inside element INDEX, or BIDI_AUTO. */
static int first_direction(const Bundle *b, int index) {
  const Node *node = &b->node[index];
  if (text_field(node)) {
    const char *value = attribute_text(node, SEM_VALUE);
    value = value ? value : node->text ? node->text : "";
    return text_first_direction(value, strlen(value));
  }
  size_t at = 0;
  for (int i = 0; i <= node->nkids; i++) {
    const Node *child = i < node->nkids ? &b->node[node->kids[i]] : NULL;
    const size_t end = !child                 ? node->text_length
                       : child->inline_offset ? child->inline_offset - 1
                                              : child->parent_text_offset;
    int found = at < end ? text_first_direction(node->text + at, end - at) : BIDI_AUTO;
    if (found == BIDI_AUTO && child && !own_direction(node->kids[i])) {
      found = first_direction(b, node->kids[i]);
    }
    if (found != BIDI_AUTO) {
      return found;
    }
    at = !child || !child->inline_offset ? end
         : child->inline_object          ? end + strlen("\xef\xbf\xbc")
                                         : end + child->text_length;
  }
  return BIDI_AUTO;
}

static int automatic_directions; /* The tree has elements with dir="auto". */

/* Their text is known once the tree is. */
static void settle_directions(Bundle *b, int first, int end) {
  for (int i = first; i < end && !automatic_directions; i++) {
    automatic_directions = css_direction_auto(&retained[i].css);
  }
  if (!automatic_directions) {
    return;
  }
  static unsigned char affected[BUNDLE_MAX_NODE];
  linked_style_pass();
  for (int i = 0; i < b->nnode; i++) {
    const int parent = b->node[i].parent;
    CssNode *css = &retained[i].css;
    affected[i] = parent >= 0 && affected[parent];
    if (css_direction_auto(css)) {
      const unsigned char rtl = first_direction(b, i) == BIDI_RTL;
      affected[i] |= rtl != css->text_rtl;
      css->text_rtl = rtl;
    }
    if (affected[i]) {
      apply_style(i);
      b->style[b->node[i].style_id] = retained[i].base;
    }
  }
  css_cache_tree(0);
}

/* A binding update that leaves every selector input alone cannot change which
 * rules match outside the rebuilt nodes. Only those nodes, styled before their
 * siblings and children were linked, need the structural pass. */
static void finish_binding_styles(Bundle *b, int first, int end) {
  linked_style_pass();
  for (int i = first; i < end; i++) {
    if (!structural_candidate[i]) {
      continue;
    }
    apply_style(i);
    b->style[b->node[i].style_id] = retained[i].base;
  }
  css_cache_tree(0);
}

/* Binding updates append to the active arena and never restore regions.
 * Keep absent rows available for a quick return, but drop them before their
 * arena is recycled or their normal lifetime expires. */
static void bindings_storage_advance(void) {
  int compact = zx_css_storage_compact();
  if (prior_count && (compact || ++prior_age >= REGION_LIFETIME)) {
    forget_prior_tree();
    binding_roots(0);
  }
  if (!compact) {
    return;
  }
  zx_css_storage_advance();
  for (int i = 0; i < zx_ui.bundle->nnode; i++) {
    Node *node = &zx_ui.bundle->node[i];
    zx_css_copy_node(&retained[i].css);
    node->key = zx_css_copy_text(node->key);
    node->image_url = zx_css_copy_text(node->image_url);
    for (int j = 0; j < node->nsem; j++) {
      if (node->sem[j].type == SEM_STRING && node->sem[j].key != SEM_VALUE) {
        node->sem[j].str = zx_css_copy_text(node->sem[j].str);
      }
    }
  }
}

int zx_ui_frame_style(ZxValue source, FrameStyle *next) {
  ZxValue transform = zx_ui_get(source, "transform"),
          opacity = zx_ui_get(source, "opacity");
  if (transform.type == ZX_VOID && opacity.type == ZX_VOID) {
    return 0;
  }
  if (transform.type != ZX_VOID) {
    if (transform.type != ZX_STRING) {
      zx_error("frame transform requires a CSS transform list");
    }
    Style parsed = {0};
    char *text = zx_to_utf8(zx_ui.runtime, transform);
    /* As in a style, a list that CSS cannot read changes nothing. */
    if (css_transform_read(&parsed, text)) {
      next->moved = 1;
      next->transform_set = parsed.transform_set;
      memcpy(next->transform, parsed.transform, sizeof next->transform);
      memcpy(next->percent, parsed.translate_percent, sizeof next->percent);
    }
    free(text);
  }
  if (opacity.type != ZX_VOID) {
    if (opacity.type != ZX_NUMBER || !isfinite(opacity.number)) {
      zx_error("frame opacity requires a finite number");
    }
    next->faded = 1;
    next->opacity = (float)fmin(1, fmax(0, opacity.number));
  }
  return 1;
}

int zx_ui_transform_frame(int index, ZxValue result) {
  Bundle *b = zx_ui.bundle;
  Style *style = &b->style[b->node[index].style_id];
  /* A running CSS animation owns the styles it samples. */
  if (style->motion) {
    return ZX_FRAME_REBUILD;
  }
  FrameStyle next = retained[index].frame;
  if (!zx_ui_frame_style(result, &next)) {
    return -1;
  }
  int ahead = b->node[index].ahead, sent = zx_ui_ahead_read(index, result);
  Style moved = *style;
  apply_frame_style(&next, &moved);
  retained[index].first_pass = retained[index].binding_pass = 0;
  retained[index].frame = next;
  zx_ui_motion_invalidate(index);
  apply_frame_style(&next, &retained[index].base);
  if (ahead == b->node[index].ahead && !memcmp(&moved, style, sizeof moved)) {
    /* The window may show the element further on than it is. */
    return sent ? ZX_FRAME_PAINT : ZX_FRAME_IDLE;
  }
  int was_faded = style->opacity_set && (style->opacity < 1 || ahead);
  *style = moved;
  /* Editors, popups and the focus ring copy the matrices around them. */
  if (zx_ui.focused_input || zx_ui.popovers.count || zx_ui.dropdown.open ||
      zx_ui.dialogs.keyboard || ui_bounds_inside_read(&zx_ui.measurements, b, index) ||
      !ui_layout_repaint_group(b, index, was_faded)) {
    return ZX_FRAME_LAYOUT;
  }
  return ZX_FRAME_PAINT;
}

typedef struct {
  int same_names, same_inputs, same_scroll;
} BindingBatch;

static int refresh_binding(int index, BindingBatch *batch) {
  Bundle *b = zx_ui.bundle;
  UiBinding mount = bindings[index];
  Node *original = &b->node[index];
  if (!mount.end_node || original->inline_offset || original->dialog_open ||
      original->popover_open) {
    return ZX_FRAME_REBUILD;
  }
  for (int i = index; i < mount.end_node; i++) {
    if (b->node[i].scene3d || b->node[i].page_artwork) {
      return ZX_FRAME_REBUILD;
    }
  }
  size_t count = (size_t)(mount.end_node - index);
  if (count > binding_capacity) {
    BindingBackup *grown = realloc(binding_backup, count * sizeof *grown);
    if (!grown) {
      zx_error("cannot allocate UI binding refresh");
    }
    binding_backup = grown;
    binding_capacity = count;
  }
  int nodes = b->nnode, styles = b->nstyle;
  binding_first = index;
  binding_limit = mount.end_node;
  binding_style_limit =
      mount.end_node < nodes ? b->node[mount.end_node].style_id : styles;
  binding_invalid = 0;
  for (int i = index; i < mount.end_node; i++) {
    Node *node = &b->node[i];
    binding_backup[i - index] = (BindingBackup){
        .node = *node,
        .input = retained[i],
        .binding = bindings[i],
        .paint = b->style[node->style_id],
        .placeholder = node->placeholder_style ? b->style[node->placeholder_style - 1]
                                               : (Style){0}};
  }
  Node parent = original->parent >= 0 ? b->node[original->parent] : (Node){.arg = -1};
  parent.nkids = retained[index].css.child_index;
  parent.text_length = original->parent_text_offset;
  parent.text = parent.text_length ? strndup(parent.text, parent.text_length) : NULL;
  int first_child = parent.nkids;
  const CssNode *css_parent = retained[index].css.parent;
  ZxValue events = zx_ui.events;
  ZxValue roots[] = {events, zx_void(), binding_values, zx_void()};
  ZxRoots guard = {zx_ui.runtime->roots, roots, 4};
  zx_ui.runtime->roots = &guard;
  roots[1] = zx_array(zx_ui.runtime, NULL, 0);
  roots[3] = zx_array(zx_ui.runtime, NULL, 0);
  binding_values = roots[3];
  ZxUiFrames frames = zx_ui.frames;
  zx_ui.frames = (ZxUiFrames){0};
  zx_ui.events = roots[1];
  b->nnode = index;
  b->nstyle = original->style_id;
  building_bindings = 1;
  zx_ui_evaluations_open();
  linked_style_pass();
  build_place = mount.place;
  build(roots[2].heap->items[index], &parent, 0, css_parent);
  css_cache_tree(0);
  zx_ui_evaluations_close();
  building_bindings = 0;
  zx_ui.runtime->jsx_generation++;
  int built = b->nnode;
  int same = !binding_invalid && parent.nkids == first_child + 1 &&
             built == mount.end_node && b->nstyle == binding_style_limit;
  for (int i = index; same && i < mount.end_node; i++) {
    BindingBackup *old = &binding_backup[i - index];
    Node *a = &old->node, *next = &b->node[i];
    same = a->tag == next->tag && a->parent == next->parent &&
           a->opener == next->opener && same_text(a->key, next->key) &&
           a->nkids == next->nkids && a->style_id == next->style_id &&
           a->placeholder_style == next->placeholder_style && !next->dialog_open &&
           !next->popover_open && (i != index || !next->inline_offset) &&
           old->binding.end - old->binding.first == bindings[i].end - bindings[i].first;
    for (size_t j = 0; same && j < sizeof binding_events / sizeof *binding_events;
         j++) {
      int previous = *(int *)((char *)a + binding_events[j].key);
      int *slot = (int *)((char *)next + binding_events[j].key);
      same = (previous == EVENT_ENTRY) == (*slot == EVENT_ENTRY);
      if (*slot != EVENT_ENTRY) {
        *slot += (int)old->binding.first - (int)bindings[i].first;
      }
    }
    int old_frame = 0, next_frame = 0;
    for (size_t j = 0; j < frames.count; j++) {
      const ZxUiFrame *frame = &frames.items[j];
      old_frame += frame->node == i ? 1 + frame->background : 0;
    }
    for (size_t j = 0; j < zx_ui.frames.count; j++) {
      const ZxUiFrame *frame = &zx_ui.frames.items[j];
      next_frame += frame->node == i ? 1 + frame->background : 0;
    }
    same = same && old_frame == next_frame;
  }
  ZxUiFrames next_frames = zx_ui.frames;
  zx_ui.frames = frames;
  zx_ui.events = events;
  binding_values = roots[2];
  b->nnode = nodes;
  b->nstyle = styles;
  if (same) {
    int same_inputs = 1;
    for (int i = index; i < mount.end_node; i++) {
      BindingBackup *old = &binding_backup[i - index];
      if (batch) {
        const CssNode *a = &old->input.css, *next = &retained[i].css;
        if (!automatic_directions && css_direction_auto(next)) {
          automatic_directions = 1;
        }
        batch->same_names &= same_text(a->tag, next->tag) &&
                             same_text(a->id, next->id) &&
                             same_text(a->classes, next->classes);
      }
      if (!batch || batch->same_inputs) {
        same_inputs =
            same_inputs && same_selector_inputs(&old->input.css, &retained[i].css,
                                                old->node.text, b->node[i].text);
      }
      for (size_t j = 0; j < old->binding.end - old->binding.first; j++) {
        zx_set(zx_ui.runtime, events, zx_number((double)(old->binding.first + j)),
               roots[1].heap->items[bindings[i].first + j]);
      }
      zx_set(zx_ui.runtime, binding_values, zx_number(i),
             roots[3].heap->items[i - index]);
      bindings[i] = old->binding;
      if (batch) {
        /* identity() hashes the exact mount bits as well as the verified
         * tag, key and position. Keep the old membership for comparison. */
        batch->same_scroll &=
            !memcmp(&old->node.mount, &b->node[i].mount, sizeof old->node.mount);
        b->node[i].scroll = old->node.scroll;
      }
      /* The parents and counts are the same, so the child lists are too. */
      b->node[i].kids = old->node.kids;
      /* Verified identical tags, parents, openers and child counts. The
       * retained array has stable addresses. Only text has a new owner. */
      CssNode *css = &retained[i].css;
      const CssNode *prior = &old->input.css;
      css->child_elements = prior->child_elements;
      css->child_count = prior->child_count;
      css->previous_sibling = prior->previous_sibling;
      css->next_sibling = prior->next_sibling;
      css->first_child = prior->first_child;
      css->type_index = prior->type_index;
      css->type_count = prior->type_count;
      css->text = b->node[i].text;
      b->node[i].image.frame_x = old->node.image.frame_x;
      b->node[i].image.frame_y = old->node.image.frame_y;
      index_interaction(i);
      ui_bounds_replace_node(&zx_ui.measurements, &old->node, &b->node[i]);
      dispose_node(&old->node);
      free((void *)old->input.css.inline_style);
    }
    if (batch) {
      /* Settle unchanged selector inputs locally. If a later edit can affect
       * another mount, the final pass revisits all candidates in tree order. */
      batch->same_inputs &= same_inputs;
      if (batch->same_inputs && css_tree_info_needed() &&
          styled_revision == css_revision()) {
        finish_binding_styles(b, index, mount.end_node);
      }
    } else {
      int restyle_all = styled_revision != css_revision();
      if (restyle_all || (css_tree_info_needed() && !same_inputs)) {
        finish_tree_styles(b, restyle_all, 0, 1);
      } else if (css_tree_info_needed()) {
        finish_binding_styles(b, index, mount.end_node);
      }
      settle_directions(b, index, mount.end_node);
      styled_revision = css_revision();
      for (int i = 0; i < nodes; i++) {
        if (misplaced(i)) {
          same = 0;
        }
        b->style[b->node[i].style_id] = retained[i].base;
      }
    }
    /* The retained picture of an enclosing row includes this subtree. Its
     * old token no longer describes what the updated producers returned. */
    zx_ui_invalidate_regions(index);
  } else {
    for (int i = index; i < built; i++) {
      dispose_node(&b->node[i]);
      free((void *)retained[i].css.inline_style);
    }
    for (int i = index; i < mount.end_node; i++) {
      BindingBackup *old = &binding_backup[i - index];
      b->node[i] = old->node;
      retained[i] = old->input;
      bindings[i] = old->binding;
      b->style[old->node.style_id] = old->paint;
      if (old->node.placeholder_style) {
        b->style[old->node.placeholder_style - 1] = old->placeholder;
      }
    }
  }
  free(parent.text);
  zx_frames_dispose(&next_frames);
  zx_ui.runtime->roots = guard.parent;
  return same ? ZX_FRAME_LAYOUT : ZX_FRAME_REBUILD;
}

static void finish_bindings(int same_scroll) {
  if (same_scroll) {
    ui_scroll_remeasure(&zx_ui.scrolling);
  } else {
    ui_scroll_sync(&zx_ui.scrolling, zx_ui.bundle);
  }
  zx_ui_scroll_start();
  zx_ui_scroll_pending(1);
  if (has_select_nodes) {
    prepare_selects();
  }
}

int zx_ui_bindings_frame(int index, ZxValue result) {
  ZxValue request = zx_ui_get(result, "bindings");
  if (request.type == ZX_VOID) {
    return -1;
  }
  if (request.type != ZX_BOOLEAN || !request.number) {
    zx_error("frame bindings requires true");
  }
  bindings_storage_advance();
  int mode = refresh_binding(index, NULL);
  if (mode == ZX_FRAME_LAYOUT) {
    finish_bindings(0);
  }
  return mode;
}

/* A release may identify the independent mounts whose producers changed.
 * Reconcile normally if a target disappeared or its structure changed. */
/* Check membership alongside attachment validation, including siblings
 * whose overflow may have changed through a structural selector. */
static int binding_misplaced(BindingBatch *batch, int i) {
  const Bundle *b = zx_ui.bundle;
  const Node *node = &b->node[i];
  if (batch->same_scroll &&
      (node->scroll != NULL) != ui_scroll_box_style(&b->style[node->style_id])) {
    batch->same_scroll = 0;
  }
  return misplaced(i);
}

int zx_ui_refresh_targets(ZxValue targets) {
  if (targets.type != ZX_ARRAY || !targets.heap->length || !styles_settled ||
      styled_revision != css_revision()) {
    return 0;
  }
  bindings_storage_advance();
  BindingBatch batch = {1, 1, 1};
  /* Small batches keep their exact mounts. Larger batches use one linear
   * validation pass instead of allocating scratch storage during input. */
  int mounts[16];
  size_t count = targets.heap->length;
  int local = count <= sizeof mounts / sizeof *mounts;
  for (size_t i = 0; i < targets.heap->length; i++) {
    ZxValue key = targets.heap->items[i];
    if (key.type != ZX_STRING) {
      return 0;
    }
    char *id = zx_ui_text_value(key);
    int index = *id ? ui_node_find(zx_ui.bundle, id) : -1;
    free(id);
    if (index < 0 || refresh_binding(index, &batch) != ZX_FRAME_LAYOUT) {
      return 0;
    }
    if (targets.heap->length != count) {
      return 0;
    }
    if (local) {
      mounts[i] = index;
    }
  }
  /* Resolve cross-target selectors once, after the final edit. */
  Bundle *b = zx_ui.bundle;
  int restyle_all = styled_revision != css_revision();
  int rematched = restyle_all || (css_tree_info_needed() && !batch.same_inputs);
  if (rematched) {
    finish_tree_styles(b, restyle_all, batch.same_names && !restyle_all, 1);
  }
  if (automatic_directions) {
    settle_directions(b, 0, b->nnode);
  }
  styled_revision = css_revision();
  /* An inline parent's attachment depends on its direct children. Include
   * that parent at every mount boundary and for external selector matches.
   * Auto direction and stylesheet changes may restyle the entire document. */
  if (!local || automatic_directions || restyle_all || !batch.same_names ||
      (rematched && structural_count > b->nnode / 2)) {
    for (int i = 0; i < b->nnode; i++) {
      if (binding_misplaced(&batch, i)) {
        return 0;
      }
    }
  } else {
    for (size_t j = 0; j < targets.heap->length; j++) {
      int root = mounts[j], parent = b->node[root].parent;
      if (parent >= 0 && misplaced(parent)) {
        return 0;
      }
      for (int i = root; i < bindings[root].end_node; i++) {
        if (binding_misplaced(&batch, i)) {
          return 0;
        }
      }
    }
    for (int j = 0; rematched && j < structural_count; j++) {
      int i = structural_order[j], parent = b->node[i].parent;
      if (binding_misplaced(&batch, i) ||
          (parent >= 0 && !structural_candidate[parent] && misplaced(parent))) {
        return 0;
      }
    }
  }
  finish_bindings(batch.same_scroll);
  return 1;
}

int zx_ui_tree_building(void) {
  return building_tree || building_bindings;
}

void zx_ui_tree_refresh(void) {
  zx_ui_tree_build(0);
}

void zx_ui_tree_build(int remeasure) {
  // Keep the old callback alive when rebuilding removes its gesture surface.
  ZxValue gesture = zx_ui_pinch_handler();
  ZxRoots gesture_root = {zx_ui.runtime->roots, &gesture, 1};
  zx_ui.runtime->roots = &gesture_root;
  zx_ui_refs_begin();

  // Paint offsets belong to a mounted, identified image. A refresh caused by
  // another control must not paint one unshifted frame between callbacks.
  if (zx_ui.frames.count > position_capacity) {
    struct FramePosition *grown =
        realloc(positions, zx_ui.frames.count * sizeof *positions);
    if (!grown) {
      zx_error("cannot retain image positions");
    }
    positions = grown;
    position_capacity = zx_ui.frames.count;
  }

  size_t moved = 0;
  for (size_t i = 0; i < zx_ui.frames.count; i++) {
    const Node *node = &zx_ui.bundle->node[zx_ui.frames.items[i].node];
    if (node->tag != UI_TAG_img || (!node->image.frame_x && !node->image.frame_y)) {
      continue;
    }
    const char *id = select_string(node, SEM_ID);
    if (!*id) {
      continue;
    }
    char *key = strdup(id);
    if (!key) {
      zx_error("cannot retain image position");
    }
    positions[moved++] =
        (struct FramePosition){key, node->image.frame_x, node->image.frame_y};
  }
  int keep = region_count != 0;
  /* A pointer pass can invalidate every root without changing the rows.
   * Retained regions already snapshot styles and can prove ancestry by
   * identity even when the positional walk stops at the root. */
  /* A first measurement can mount the list on the next pass. No row
   * regions exist yet, but the surrounding controls already have styles.
   * Never overwrite the snapshot reserved for a temporarily absent list. */
  int reuse = (paged_tree || remeasure) && !prior_count && reusable_root(zx_ui.bundle);
  style_count = (keep || reuse) && styles_settled && styled_revision == css_revision()
                    ? zx_ui.bundle->nnode
                    : 0;
  paged_tree = next_root = 0;
  if (keep) {
    forget_prior_tree();
    save_prior_tree();
  }
  if (keep || style_count) {
    save_styles(zx_ui.bundle->nnode);
    for (int i = 0; i < style_count; i++) {
      prior_styles[i].next_child = bindings[i].end_node;
    }
  }
  snapshot_document_handles();
  lookup_snapshot();
  zx_ui_ahead_rebuild();
  clear_tree(keep);
  /* IDs, classes and attributes live in the old CSS arena. Advancing leaves
   * it intact through build(). Inline declarations are separately allocated
   * and owned by the snapshot until the build or region transfer finishes. */
  if (keep || style_count) {
    zx_css_storage_advance();
  } else {
    zx_css_storage_clear(0);
  }
  zx_ui.frames.count = 0;
  zx_ui.close_event = -1;
  choice_begin(&zx_ui.choices);
  range_begin(&zx_ui.ranges);
  field_begin(&zx_ui.fields);
  sync_stylesheets();
  size_t styles_before = zx_ui.stylesheet_count;
  ZxRoots prior = {zx_ui.runtime->roots, &prior_roots, 1};
  zx_ui.runtime->roots = &prior;
  zx_ui.events = zx_array(zx_ui.runtime, NULL, 0);
  zx_ui.runtime->retained = zx_ui.events;
  region_tokens = zx_void();
  binding_values = zx_array(zx_ui.runtime, NULL, 0);
  binding_roots(0);
  names_ready = 0;
  zx_ui_evaluations_open();
  css_cache_tree(1);
  building_tree = 1;
  build_place = (BuildPlace){0};
  build(zx_ui.runtime->root, NULL, 0, NULL);
  building_tree = 0;
  refresh_document_handles();
  if (!keep) {
    for (int i = 0; i < style_count; i++) {
      free((void *)prior_styles[i].css.inline_style);
    }
  }
  style_count = 0;
  bundle_link_children(zx_ui.bundle);
  css_cache_tree(0);
  zx_ui_evaluations_close();
  zx_ui.runtime->jsx_generation++;
  int restyle_all = sync_document_styles();
  sync_stylesheets();
  if (styles_before != zx_ui.stylesheet_count) {
    restyle_all = 1;
  }
  if (zx_ui.viewport_w <= 0 && zx_ui.viewport_h <= 0 && zx_ui.bundle->scene.w > 0 &&
      zx_ui.bundle->scene.h > 0) {
    unsigned long revision = css_revision();
    css_viewport(zx_ui.bundle->scene.w, zx_ui.bundle->scene.h);
    restyle_all |= revision != css_revision();
  }
  if (restyle_all) {
    css_cache_tree(1);
    compute_document_styles(0);
    for (int i = 0; i < zx_ui.bundle->nnode; i++) {
      apply_style(i);
      zx_ui.bundle->style[zx_ui.bundle->node[i].style_id] = retained[i].base;
    }
    css_cache_tree(0);
  }
  for (size_t i = 0; i < moved; i++) {
    for (size_t j = 0; j < zx_ui.frames.count; j++) {
      Node *node = &zx_ui.bundle->node[zx_ui.frames.items[j].node];
      if (node->tag == UI_TAG_img &&
          !strcmp(select_string(node, SEM_ID), positions[i].id)) {
        node->image.frame_x = positions[i].x;
        node->image.frame_y = positions[i].y;
        break;
      }
    }
    free(positions[i].id);
  }
  if (css_tree_info_needed()) {
    finish_tree_styles(zx_ui.bundle, styles_before != zx_ui.stylesheet_count, 0, 0);
  }
  automatic_directions = 0;
  settle_directions(zx_ui.bundle, 0, zx_ui.bundle->nnode);
  styled_revision = css_revision();
  if (prior_count && !region_count && prior_age < REGION_LIFETIME &&
      styles_before == zx_ui.stylesheet_count) {
    keep_prior_rows();
  } else {
    forget_prior_tree();
  }
  zx_ui.runtime->roots = prior.parent;
  zx_ui_pinch_reconcile(gesture, 0);
  zx_ui.runtime->roots = gesture_root.parent;
  styles_settled = styles_before == zx_ui.stylesheet_count;
  ui_scroll_sync(&zx_ui.scrolling, zx_ui.bundle);
  zx_ui_scroll_start();
  zx_ui_scroll_pending(1);
  choice_end(&zx_ui.choices);
  range_end(&zx_ui.ranges);
  field_end(&zx_ui.fields);
  prepare_selects();
  zx_ui_dispatch_image_errors();
  zx_ui_refs_refresh(-1);
  zx_ui_refs_end();
  zx_safepoint(zx_ui.runtime);
}
