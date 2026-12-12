#include "internal.h"
#include "../../ui/css/font.h"
#include "../styles.h"
#include "../../ui/svg.h"
#include "../../ui/gauge.h"
#include "../../ui/scene3d.h"
#include "../scene3d_values.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static ZxValue *evaluations;
static size_t evaluation_count, evaluation_capacity, evaluation_base;
static ZxRoots evaluation_roots;
static int evaluating;

void zx_ui_evaluations_open(void) {
  evaluation_count = evaluation_base = 0;
  evaluation_roots = (ZxRoots){zx_ui.runtime->roots, evaluations, 0};
  zx_ui.runtime->roots = &evaluation_roots;
  evaluating = 1;
}

void zx_ui_evaluations_close(void) {
  zx_ui.runtime->roots = evaluation_roots.parent;
  evaluation_count = evaluation_base = 0;
  evaluating = 0;
}

size_t zx_ui_evaluations_enter(void) {
  size_t previous = evaluation_base;
  evaluation_base = evaluation_count;
  return previous;
}

void zx_ui_evaluations_leave(size_t previous) {
  evaluation_count = evaluation_base;
  evaluation_roots.count = evaluation_count;
  evaluation_base = previous;
}

static void remember(ZxValue function, ZxValue result) {
  if (evaluation_count + 2 > evaluation_capacity) {
    size_t capacity = evaluation_capacity ? evaluation_capacity * 2 : 256;
    ZxValue *grown = realloc(evaluations, capacity * sizeof *grown);
    if (!grown) {
      zx_error("out of memory");
    }
    evaluations = grown;
    evaluation_capacity = capacity;
    evaluation_roots.values = evaluations;
  }
  evaluations[evaluation_count++] = function;
  evaluations[evaluation_count++] = result;
  evaluation_roots.count = evaluation_count;
}

static int key_matches(ZxValue key, const char *name, size_t length) {
  if (key.type != ZX_STRING || key.heap->length != length) {
    return 0;
  }
  for (size_t i = 0; i < length; i++) {
    if (key.heap->text[i] != (unsigned char)name[i]) {
      return 0;
    }
  }
  return 1;
}

int zx_ui_key_is(ZxValue key, const char *name) {
  return key_matches(key, name, strlen(name));
}

static int key_is_folded(ZxValue key, const char *name) {
  size_t length = strlen(name);
  if (key.type != ZX_STRING || key.heap->length != length) {
    return 0;
  }
  for (size_t i = 0; i < length; i++) {
    uint16_t unit = key.heap->text[i];
    if ((unit >= 'A' && unit <= 'Z' ? unit + 32 : unit) != (unsigned char)name[i]) {
      return 0;
    }
  }
  return 1;
}

ZxValue zx_ui_get(ZxValue value, const char *key) {
  if (value.type == ZX_OBJECT) {
    size_t length = strlen(key);
    for (size_t i = 0; i < value.heap->length; i++) {
      if (key_matches(value.heap->keys[i], key, length)) {
        return value.heap->items[i];
      }
    }
    return zx_void();
  }
  return zx_get(zx_ui.runtime, value, zx_utf8(zx_ui.runtime, key));
}

ZxValue zx_ui_evaluate(ZxValue value) {
  if (value.type != ZX_FUNCTION) {
    return value;
  }
  if (!evaluating) {
    return zx_call(zx_ui.runtime, value, NULL, 0);
  }
  for (size_t i = evaluation_base; i < evaluation_count; i += 2) {
    if (evaluations[i].heap == value.heap) {
      return evaluations[i + 1];
    }
  }
  ZxValue result = zx_call(zx_ui.runtime, value, NULL, 0);
  remember(value, result);
  return result;
}

int zx_ui_numeric(ZxValue props, const char *name, int initial) {
  ZxValue value = zx_ui_evaluate(zx_ui_get(props, name));
  return value.type == ZX_NUMBER ? (int)value.number : initial;
}

char *zx_ui_text_value(ZxValue value) {
  return zx_to_utf8(zx_ui.runtime, zx_ui_evaluate(value));
}

unsigned long zx_ui_color(ZxValue value, unsigned long initial) {
  value = zx_ui_evaluate(value);
  if (value.type == ZX_VOID) {
    return initial;
  }
  char *s = zx_ui_text_value(value);
  char *end;
  unsigned long rgb = strtoul(s[0] == '#' ? s + 1 : s, &end, 16);
  if (*end) {
    zx_error("invalid UI color %s", s);
  }
  if (strlen(s) == 4 && s[0] == '#') {
    rgb = ((rgb & 0xf00) << 12) | ((rgb & 0xf00) << 8) | ((rgb & 0xf0) << 8) |
          ((rgb & 0xf0) << 4) | ((rgb & 15) << 4) | (rgb & 15);
  }
  free(s);
  return rgb;
}

void css_font_family(Style *style, const char *value) {
  int index =
      css_font_stack_register(value, &zx_ui.bundle->nfontstacks,
                              zx_ui.bundle->fontstack_len, zx_ui.bundle->fontstacks);
  if (!index) {
    zx_error("invalid font family or too many font stacks");
  }
  style->font = (unsigned char)index;
  style->flags |= STYLE_FONT;
}

void zx_ui_append(char **to, const char *part) {
  size_t a = strlen(*to), n = strlen(part);
  char *p = realloc(*to, a + n + 1);
  if (!p) {
    zx_error("out of memory");
  }
  memcpy(p + a, part, n + 1);
  *to = p;
}

void zx_ui_sem(Node *node, int key, ZxValue value) {
  if (value.type == ZX_VOID) {
    return;
  }
  if (key == SEM_HASPOPUP && value.type == ZX_BOOLEAN) {
    value = zx_text(zx_ui.runtime, value);
  }
  if (value.type == ZX_NUMBER &&
      (key == SEM_VALUE || key == SEM_VALUENOW || key == SEM_VALUEMIN ||
       key == SEM_VALUEMAX || key == SEM_MIN || key == SEM_MAX || key == SEM_STEP ||
       key == SEM_TABINDEX || key == SEM_LOW || key == SEM_HIGH || key == SEM_OPTIMUM ||
       key == SEM_FORM)) {
    value = zx_text(zx_ui.runtime, value);
  }
  if (node->nsem >= BUNDLE_MAX_SEM) {
    zx_error("too many semantic attributes");
  }
  SemAttr *a = &node->sem[node->nsem++];
  a->key = (unsigned char)key;
  if (value.type == ZX_BOOLEAN) {
    a->type = SEM_BOOL;
    a->int_value = zx_truth(value);
  } else if (value.type == ZX_NUMBER) {
    a->type = SEM_INT;
    a->int_value = (int)value.number;
  } else {
    a->type = SEM_STRING;
    a->str = zx_ui_text_value(value);
  }
}

/* A missing bit rules out a name. Collisions still use exact UTF-16 comparison. */
static uint64_t property_bit(unsigned first, unsigned last, size_t length) {
  return UINT64_C(1) << ((first + 3 * last + 7 * length) & 63);
}

static uint64_t property_mask(ZxValue props) {
  uint64_t mask = 0;
  for (size_t i = 0; i < props.heap->length; i++) {
    ZxValue key = props.heap->keys[i];
    if (key.type == ZX_STRING && key.heap->length) {
      size_t length = key.heap->length;
      mask |= property_bit(key.heap->text[0], key.heap->text[length - 1], length);
    }
  }
  return mask;
}

void zx_ui_semantics(Node *node, ZxValue props) {
  /* Preserve evaluation order, including aliases that share a semantic key. */
  static const struct {
    const char *name;
    unsigned char length, key;
  } fields[] = {

#define FIELD(name, key) {name, sizeof(name) - 1, key}
      FIELD("id", SEM_ID),
      FIELD("role", SEM_ROLE),
      FIELD("href", SEM_HREF),
      FIELD("for", SEM_FOR),
      FIELD("alt", SEM_ALT),
      FIELD("title", SEM_TITLE),
      FIELD("aria-label", SEM_ARIA_LABEL),
      FIELD("aria-labelledby", SEM_ARIA_LABELLEDBY),
      FIELD("aria-describedby", SEM_ARIA_DESCRIBEDBY),
      FIELD("aria-details", SEM_ARIA_DETAILS),
      FIELD("aria-disabled", SEM_ARIA_DISABLED),
      FIELD("aria-checked", SEM_ARIA_CHECKED),
      FIELD("aria-expanded", SEM_ARIA_EXPANDED),
      FIELD("aria-selected", SEM_ARIA_SELECTED),
      FIELD("aria-required", SEM_ARIA_REQUIRED),
      FIELD("aria-hidden", SEM_ARIA_HIDDEN),
      FIELD("aria-controls", SEM_ARIA_CONTROLS),
      FIELD("aria-owns", SEM_ARIA_OWNS),
      FIELD("aria-activedescendant", SEM_ARIA_ACTIVEDESCENDANT),
      FIELD("value", SEM_VALUE),
      FIELD("placeholder", SEM_PLACEHOLDER),
      FIELD("name", SEM_NAME),
      FIELD("type", SEM_TYPE),
      FIELD("target", SEM_TARGET),
      FIELD("rel", SEM_REL),
      FIELD("lang", SEM_LANG),
      FIELD("level", SEM_LEVEL),
      FIELD("aria-valuenow", SEM_VALUENOW),
      FIELD("aria-valuemin", SEM_VALUEMIN),
      FIELD("aria-valuemax", SEM_VALUEMAX),
      FIELD("aria-valuetext", SEM_VALUETEXT),
      FIELD("aria-live", SEM_LIVE),
      FIELD("aria-current", SEM_CURRENT),
      FIELD("aria-pressed", SEM_PRESSED),
      FIELD("aria-orientation", SEM_ORIENTATION),
      FIELD("readonly", SEM_READONLY),
      FIELD("disabled", SEM_DISABLED),
      FIELD("checked", SEM_CHECKED),
      FIELD("required", SEM_REQUIRED),
      FIELD("htmlFor", SEM_FOR),
      FIELD("maxLength", SEM_MAXLENGTH),
      FIELD("minLength", SEM_MINLENGTH),
      FIELD("min", SEM_MIN),
      FIELD("max", SEM_MAX),
      FIELD("step", SEM_STEP),
      FIELD("pattern", SEM_PATTERN),
      FIELD("autoComplete", SEM_AUTOCOMPLETE),
      FIELD("inputMode", SEM_INPUTMODE),
      FIELD("multiple", SEM_MULTIPLE),
      FIELD("accept", SEM_ACCEPT),
      FIELD("autoFocus", SEM_AUTOFOCUS),
      FIELD("readOnly", SEM_READONLY),
      FIELD("selected", SEM_SELECTED),
      FIELD("label", SEM_LABEL),
      FIELD("maxlength", SEM_MAXLENGTH),
      FIELD("minlength", SEM_MINLENGTH),
      FIELD("autocomplete", SEM_AUTOCOMPLETE),
      FIELD("inputmode", SEM_INPUTMODE),
      FIELD("autofocus", SEM_AUTOFOCUS),
      FIELD("tabIndex", SEM_TABINDEX),
      FIELD("tabindex", SEM_TABINDEX),
      FIELD("aria-haspopup", SEM_HASPOPUP),
      FIELD("form", SEM_FORM),
      FIELD("command", SEM_COMMAND),
      FIELD("commandfor", SEM_COMMANDFOR),
      FIELD("commandFor", SEM_COMMANDFOR),
      FIELD("low", SEM_LOW),
      FIELD("high", SEM_HIGH),
      FIELD("optimum", SEM_OPTIMUM),
#undef FIELD
  };
  size_t count = props.heap->length;
  uint64_t mask = property_mask(props);
  for (size_t i = 0; mask && i < sizeof fields / sizeof *fields; i++) {
    const char *name = fields[i].name;
    size_t length = fields[i].length;
    if (!(mask & property_bit(name[0], name[length - 1], length))) {
      continue;
    }
    int key = fields[i].key;
    ZxValue value = zx_ui_evaluate(zx_ui_get(props, name));
    if ((value.type == ZX_NULL || value.type == ZX_BOOLEAN) &&
        (key == SEM_FORM || (key == SEM_VALUE && ui_gauge_kind(node)))) {
      value = zx_truth(value) ? zx_utf8(zx_ui.runtime, "") : zx_void();
    }
    zx_ui_sem(node, key, value);
    /* A reactive property can append new fields while it is evaluated. */
    if (props.heap->length != count) {
      count = props.heap->length;
      mask = property_mask(props);
    }
  }

  if (ui_form_control(node) && !ui_node_flag(node, SEM_DISABLED) &&
      ui_form_disabled_by_fieldset(zx_ui.bundle, node->arg)) {
    for (int i = 0; i < node->nsem; i++) {
      if (node->sem[i].key == SEM_DISABLED) {
        node->sem[i].int_value = 1;
        return;
      }
    }
    zx_ui_sem(node, SEM_DISABLED, zx_boolean(1));
  }
}

const char *zx_ui_node_string(const Node *node, int key) {
  for (int i = 0; i < node->nsem; i++) {
    if (node->sem[i].key == key && node->sem[i].type == SEM_STRING) {
      return node->sem[i].str;
    }
  }
  return "";
}

int zx_ui_node_flag(const Node *node, int key) {
  return ui_node_flag(node, key);
}

int zx_ui_tag(ZxValue name) {
  for (int tag = 1; tag < UI_TAG_LIMIT; tag++) {
    const UiElement *element = &ui_elements[tag];
    if (key_matches(name, element->name, element->length)) {
      return tag;
    }
  }
  zx_error("unsupported UI element %s", zx_ui_text_value(name));
}

void zx_ui_svg_properties(Node *node, const char *name, ZxValue props) {
  node->svg = svg_create(name);
  if (node->svg) {
    for (size_t i = 0; i < props.heap->length; i++) {
      char *key = zx_ui_text_value(props.heap->keys[i]);
      if (strncmp(key, "on", 2)) {
        ZxValue v = zx_ui_evaluate(props.heap->items[i]);
        if (v.type != ZX_VOID && v.type != ZX_NULL) {
          char *value = zx_ui_text_value(v);
          svg_attribute(node->svg, key, value);
          free(value);
        }
      }
      free(key);
    }
  }
}

static ZxValue scene3d_evaluate(void *host, ZxValue value) {
  (void)host;
  return zx_ui_evaluate(value);
}

static int scene3d_image_value(void *host, ZxValue value, AppImage *image) {
  (void)host;
  return zx_ui_image_resource(value, image);
}

void zx_ui_scene3d_properties(Node *node, const char *name, ZxValue props) {
  ZxScene3dValues values = {zx_ui.runtime, NULL, scene3d_evaluate, scene3d_image_value};
  node->scene3d = zx_scene3d_properties(&values, name, props);
}

int zx_ui_image_resource(ZxValue source, AppImage *image) {
  ZxValue reference = zx_ui_get(source, "__ziranResource");
  ZxValue handle = zx_ui_get(source, "__ziranImage");
  const ZxImageProvider *provider =
      handle.type == ZX_NUMBER && handle.number >= 1 && handle.number <= 2147483647 &&
              floor(handle.number) == handle.number
          ? zx_image_provider_for(zx_ui.runtime, (int)handle.number)
          : NULL;
  if (provider) {
    *image = (AppImage){.resource = -(int)handle.number,
                        .load = provider->load,
                        .result = provider->result,
                        .source = provider->host};
    return 1;
  }
  if (reference.type != ZX_NUMBER || reference.number < 0 ||
      reference.number >= zx_ui.runtime->program.resource_count ||
      floor(reference.number) != reference.number) {
    return 0;
  }
  uint32_t index = (uint32_t)reference.number;
  ZxResource *resource = &zx_ui.runtime->program.resources[index];
  if (strcmp(resource->mime, "image/png") && strcmp(resource->mime, "image/webp") &&
      strcmp(resource->mime, "image/avif") &&
      strcmp(resource->mime, "image/x-ziran-rgba")) {
    zx_error("unsupported image resource MIME type");
  }
  if (!resource->length) {
    zx_error("empty image resource");
  }
  *image = (AppImage){.bytes = resource->bytes,
                      .length = resource->length,
                      .mime = resource->mime,
                      .resource = (int)index};
  return 1;
}

void zx_ui_image_properties(Node *node, ZxValue props) {
  ZxValue source = zx_ui_evaluate(zx_ui_get(props, "src"));
  if (!zx_ui_image_resource(source, &node->image)) {
    zx_error("img src must be an image resource or a live image handle");
  }
  ZxValue tint = zx_ui_evaluate(zx_ui_get(props, "imageColor"));
  if (tint.type == ZX_STRING && key_is_folded(tint, "currentcolor")) {
    node->image.tinted = APP_IMAGE_TINT_CURRENT;
  } else if (tint.type != ZX_VOID) {
    char *hex = zx_ui_text_value(tint);
    size_t length = strlen(hex);
    if (hex[0] != '#' || (length != 4 && length != 7)) {
      zx_error("invalid image color");
    }
    for (size_t i = 1; i < length; i++) {
      if (!((hex[i] >= '0' && hex[i] <= '9') || (hex[i] >= 'a' && hex[i] <= 'f') ||
            (hex[i] >= 'A' && hex[i] <= 'F'))) {
        zx_error("invalid image color");
      }
    }
    free(hex);
    node->image.tinted = 1;
    node->image.tint = zx_ui_color(tint, 0);
  }
  const char *names[] = {"srcX", "srcY", "srcWidth", "srcHeight"};
  int *crop[] = {&node->image.sx, &node->image.sy, &node->image.sw, &node->image.sh};
  for (int i = 0; i < 4; i++) {
    ZxValue v = zx_ui_evaluate(zx_ui_get(props, names[i]));
    if (v.type == ZX_VOID) {
      continue;
    }
    if (v.type != ZX_NUMBER || !isfinite(v.number) || v.number < 0 ||
        v.number > 32767 || floor(v.number) != v.number) {
      zx_error("invalid image source rectangle");
    }
    *crop[i] = (int)v.number;
  }
}

static int bind_event(ZxValue props, const char *name) {
  ZxValue handler = zx_ui_get(props, name);
  if (handler.type != ZX_FUNCTION) {
    return EVENT_ENTRY;
  }
  int index = (int)zx_ui.events.heap->length;
  zx_set(zx_ui.runtime, zx_ui.events, zx_number(index), handler);
  return index;
}

void zx_ui_bind_events(Node *node, ZxValue props, int id) {
  node->pointer_middle = zx_truth(zx_ui_get(props, "pointerMiddle"));
  node->dismiss_event = EVENT_ENTRY;
  size_t i = 0;
  while (i < props.heap->length && props.heap->items[i].type != ZX_FUNCTION) {
    i++;
  }
  if (i == props.heap->length) {
    return;
  }
  static const char *const pointer_names[] = {"onPointerDown",  "onPointerMove",
                                              "onPointerUp",    "onPointerCancel",
                                              "onPointerEnter", "onPointerLeave"};
  for (size_t p = 0; p < sizeof pointer_names / sizeof *pointer_names; p++) {
    node->pointer_event[p] = bind_event(props, pointer_names[p]);
  }
  node->wheel_event = bind_event(props, "onWheel");
  node->event = bind_event(props, "onClick");
  node->submit_event = bind_event(props, "onSubmit");
  node->context_event = bind_event(props, "onContextMenu");
  node->key_event = bind_event(props, "onKeyDown");
  int frame = bind_event(props, "onFrame");
  if (frame != EVENT_ENTRY) {
    zx_frames_add(&zx_ui.frames, id, frame);
  }
  node->cancel_event = bind_event(props, "onCancel");
  node->dismiss_event = bind_event(props, "onDismiss");
  node->input_event = bind_event(props, "onInput");
  node->selection_event = bind_event(props, "onSelectionChange");
  node->change_event = bind_event(props, "onChange");
}
