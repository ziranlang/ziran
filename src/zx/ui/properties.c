#include "internal.h"
#include "../styles.h"
#include "../../ui/svg.h"
#include "../../ui/scene3d.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

const char *const zx_ui_tags[] = {
#define X(n, k, m, p, s) #n,
    ELEMENTS(X)
#undef X
};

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

static int key_is(ZxValue key, const char *name) {
  size_t length = strlen(name);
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
    for (size_t i = 0; i < value.heap->length; i++) {
      if (key_is(value.heap->keys[i], key)) {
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

int bundle_tag_valid(int tag) {
  return tag >= 1 && tag <= (int)(sizeof zx_ui_tags / sizeof *zx_ui_tags);
}

void css_font_family(Style *style, const char *value) {
  char families[BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME] = {{0}};
  char *copy = strdup(value), *save = NULL;
  int n = 0;
  for (char *p = strtok_r(copy, ",", &save); p && n < BUNDLE_MAX_FONTFAM;
       p = strtok_r(NULL, ",", &save)) {
    while (*p == ' ' || *p == '\'' || *p == '"') {
      p++;
    }
    size_t len = strlen(p);
    while (len && (p[len - 1] == ' ' || p[len - 1] == '\'' || p[len - 1] == '"')) {
      p[--len] = 0;
    }
    snprintf(families[n++], BUNDLE_FONTNAME, "%s", p);
  }
  int index = 1;
  while (index < zx_ui.bundle->nfontstacks &&
         (zx_ui.bundle->fontstack_len[index] != n ||
          memcmp(zx_ui.bundle->fontstacks[index], families, sizeof families))) {
    index++;
  }
  if (index == zx_ui.bundle->nfontstacks) {
    if (index >= BUNDLE_MAX_FONTSTACKS) {
      zx_error("too many font stacks");
    }
    zx_ui.bundle->nfontstacks++;
    zx_ui.bundle->fontstack_len[index] = n;
    memcpy(zx_ui.bundle->fontstacks[index], families, sizeof families);
  }
  style->font = (unsigned char)index;
  style->flags |= STYLE_FONT;
  free(copy);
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
       key == SEM_TABINDEX)) {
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

void zx_ui_semantics(Node *node, ZxValue props) {
  static const char *names[] = {"id",
                                "role",
                                "href",
                                "for",
                                "alt",
                                "title",
                                "aria-label",
                                "aria-labelledby",
                                "aria-describedby",
                                "aria-details",
                                "aria-disabled",
                                "aria-checked",
                                "aria-expanded",
                                "aria-selected",
                                "aria-required",
                                "aria-hidden",
                                "aria-controls",
                                "aria-owns",
                                "aria-activedescendant",
                                "value",
                                "placeholder",
                                "name",
                                "type",
                                "target",
                                "rel",
                                "lang",
                                "level",
                                "aria-valuenow",
                                "aria-valuemin",
                                "aria-valuemax",
                                "aria-valuetext",
                                "aria-live",
                                "aria-current",
                                "aria-pressed",
                                "aria-orientation",
                                "readonly",
                                "disabled",
                                "checked",
                                "required"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    zx_ui_sem(node, (int)i, zx_ui_evaluate(zx_ui_get(props, names[i])));
  }

  static const struct {
    const char *name;
    int key;
  } extra[] = {{"maxLength", SEM_MAXLENGTH},
               {"minLength", SEM_MINLENGTH},
               {"min", SEM_MIN},
               {"max", SEM_MAX},
               {"step", SEM_STEP},
               {"pattern", SEM_PATTERN},
               {"autoComplete", SEM_AUTOCOMPLETE},
               {"inputMode", SEM_INPUTMODE},
               {"multiple", SEM_MULTIPLE},
               {"accept", SEM_ACCEPT},
               {"autoFocus", SEM_AUTOFOCUS},
               {"readOnly", SEM_READONLY},
               {"selected", SEM_SELECTED},
               {"label", SEM_LABEL},
               {"maxlength", SEM_MAXLENGTH},
               {"minlength", SEM_MINLENGTH},
               {"autocomplete", SEM_AUTOCOMPLETE},
               {"inputmode", SEM_INPUTMODE},
               {"autofocus", SEM_AUTOFOCUS},
               {"tabIndex", SEM_TABINDEX},
               {"tabindex", SEM_TABINDEX},
               {"aria-haspopup", SEM_HASPOPUP}};

  for (size_t i = 0; i < sizeof extra / sizeof *extra; i++) {
    zx_ui_sem(node, extra[i].key, zx_ui_evaluate(zx_ui_get(props, extra[i].name)));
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
  for (int i = 0; i < node->nsem; i++) {
    if (node->sem[i].key == key) {
      return node->sem[i].type == SEM_BOOL || node->sem[i].type == SEM_INT
                 ? node->sem[i].int_value != 0
                 : 1;
    }
  }
  return 0;
}

int zx_ui_tag(const char *name) {
  for (size_t i = 0; i < sizeof zx_ui_tags / sizeof *zx_ui_tags; i++) {
    if (!strcmp(name, zx_ui_tags[i])) {
      return (int)i + 1;
    }
  }
  zx_error("unsupported UI element %s", name);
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

static int scene3d_generic_property(const char *key) {
  static const char *const generic[] = {"children", "key",    "id",    "className",
                                        "style",    "when",   "title", "role",
                                        "tabIndex", "hidden", NULL};
  for (size_t i = 0; generic[i]; i++) {
    if (!strcmp(key, generic[i])) {
      return 1;
    }
  }
  return !strncmp(key, "on", 2) || !strncmp(key, "aria-", 5);
}

static double *scene3d_number_array(ZxValue array, const char *key, size_t *count) {
  *count = array.heap->length;
  double *numbers = malloc((*count ? *count : 1) * sizeof *numbers);
  if (!numbers) {
    zx_error("cannot allocate 3D property %s", key);
  }
  for (size_t i = 0; i < *count; i++) {
    ZxValue item = zx_ui_evaluate(array.heap->items[i]);
    if (item.type != ZX_NUMBER) {
      free(numbers);
      return NULL;
    }
    numbers[i] = item.number;
  }
  return numbers;
}

static void scene3d_arguments(Scene3dNode *scene, ZxValue args) {
  if (args.type != ZX_ARRAY) {
    zx_error("three element args must be an array");
  }
  for (size_t i = 0; i < args.heap->length; i++) {
    ZxValue item = zx_ui_evaluate(args.heap->items[i]);
    if (item.type == ZX_NUMBER || item.type == ZX_BOOLEAN) {
      scene3d_argument_number(scene, i, item.number);
    } else if (item.type == ZX_STRING) {
      char *text = zx_ui_text_value(item);
      scene3d_argument_text(scene, i, text);
      free(text);
    } else if (item.type == ZX_ARRAY) {
      size_t count;
      double *numbers = scene3d_number_array(item, "args", &count);
      if (!numbers) {
        zx_error("three element args arrays must contain numbers");
      }
      scene3d_argument_numbers(scene, i, numbers, count);
      free(numbers);
    } else {
      zx_error("three element args must be numbers, strings or number arrays");
    }
  }
}

static void scene3d_uniforms(Scene3dNode *scene, ZxValue uniforms) {
  if (uniforms.type != ZX_OBJECT) {
    zx_error("uniforms must be an object of { value } entries");
  }
  for (size_t i = 0; i < uniforms.heap->length; i++) {
    char *name = zx_ui_text_value(uniforms.heap->keys[i]);
    ZxValue entry = zx_ui_evaluate(uniforms.heap->items[i]);
    ZxValue value =
        entry.type == ZX_OBJECT ? zx_ui_evaluate(zx_ui_get(entry, "value")) : zx_void();
    AppImage image;
    if (value.type == ZX_NUMBER || value.type == ZX_BOOLEAN) {
      scene3d_uniform_number(scene, name, value.number);
    } else if (value.type == ZX_STRING) {
      char *color = zx_ui_text_value(value);
      scene3d_uniform_color(scene, name, color);
      free(color);
    } else if (value.type == ZX_ARRAY) {
      size_t count;
      double *numbers = scene3d_number_array(value, name, &count);
      if (!numbers) {
        zx_error("uniform %s arrays must contain numbers", name);
      }
      scene3d_uniform_vector(scene, name, numbers, count);
      free(numbers);
    } else if (value.type == ZX_OBJECT && zx_ui_image_resource(value, &image)) {
      scene3d_uniform_image(scene, name, image);
    } else {
      zx_error("uniform %s needs { value: number, numbers, color or image }", name);
    }
    free(name);
  }
}

static void scene3d_property(Scene3dNode *scene, const char *key, ZxValue value) {
  AppImage image;
  if (value.type == ZX_VOID || value.type == ZX_NULL) {
    return;
  }
  if (value.type == ZX_NUMBER || value.type == ZX_BOOLEAN) {
    scene3d_number(scene, key, value.number);
  } else if (value.type == ZX_STRING) {
    char *text = zx_ui_text_value(value);
    scene3d_text(scene, key, text);
    free(text);
  } else if (value.type == ZX_ARRAY && !strcmp(key, "args")) {
    scene3d_arguments(scene, value);
  } else if (value.type == ZX_ARRAY) {
    size_t count;
    double *numbers = scene3d_number_array(value, key, &count);
    if (!numbers) {
      zx_error("3D property %s must contain numbers", key);
    }
    scene3d_numbers(scene, key, numbers, count);
    free(numbers);
  } else if (value.type == ZX_OBJECT && !strcmp(key, "uniforms")) {
    scene3d_uniforms(scene, value);
  } else if (value.type == ZX_OBJECT && zx_ui_image_resource(value, &image)) {
    scene3d_image(scene, key, image);
  } else if (value.type == ZX_OBJECT) {
    for (size_t i = 0; i < value.heap->length; i++) {
      char *field = zx_ui_text_value(value.heap->keys[i]);
      size_t length = strlen(key) + strlen(field) + 2;
      char *pierced = malloc(length);
      if (!pierced) {
        zx_error("cannot allocate 3D property %s", key);
      }
      snprintf(pierced, length, "%s-%s", key, field);
      scene3d_property(scene, pierced, zx_ui_evaluate(value.heap->items[i]));
      free(pierced);
      free(field);
    }
  } else {
    zx_error("unsupported value for 3D property %s", key);
  }
}

void zx_ui_scene3d_properties(Node *node, const char *name, ZxValue props) {
  node->scene3d = scene3d_create(name);
  if (!node->scene3d) {
    return;
  }
  for (size_t i = 0; i < props.heap->length; i++) {
    char *key = zx_ui_text_value(props.heap->keys[i]);
    if (!scene3d_generic_property(key)) {
      scene3d_property(node->scene3d, key, zx_ui_evaluate(props.heap->items[i]));
    }
    free(key);
  }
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
      strcmp(resource->mime, "image/avif")) {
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

void zx_ui_bind_events(Node *node, ZxValue props, int id) {
  node->pointer_middle = zx_truth(zx_ui_get(props, "pointerMiddle"));
  static const char *pointer_names[] = {"onPointerDown",  "onPointerMove",
                                        "onPointerUp",    "onPointerCancel",
                                        "onPointerEnter", "onPointerLeave"};
  for (int i = 0; i < 6; i++) {
    ZxValue handler = zx_ui_get(props, pointer_names[i]);
    if (handler.type == ZX_FUNCTION) {
      node->pointer_event[i] = (int)zx_ui.events.heap->length;
      zx_set(zx_ui.runtime, zx_ui.events, zx_number((double)zx_ui.events.heap->length),
             handler);
    }
  }
  ZxValue wheel = zx_ui_get(props, "onWheel");
  if (wheel.type == ZX_FUNCTION) {
    node->wheel_event = (int)zx_ui.events.heap->length;
    zx_set(zx_ui.runtime, zx_ui.events, zx_number((double)zx_ui.events.heap->length),
           wheel);
  }
  ZxValue click = zx_ui_get(props, "onClick");
  if (click.type == ZX_FUNCTION) {
    node->event = (int)zx_ui.events.heap->length;
    zx_set(zx_ui.runtime, zx_ui.events, zx_number((double)zx_ui.events.heap->length),
           click);
  }
  ZxValue context = zx_ui_get(props, "onContextMenu");
  if (context.type == ZX_FUNCTION) {
    node->context_event = (int)zx_ui.events.heap->length;
    zx_set(zx_ui.runtime, zx_ui.events, zx_number((double)zx_ui.events.heap->length),
           context);
  }
  ZxValue keydown = zx_ui_get(props, "onKeyDown");
  if (keydown.type == ZX_FUNCTION) {
    node->key_event = (int)zx_ui.events.heap->length;
    zx_set(zx_ui.runtime, zx_ui.events, zx_number((double)zx_ui.events.heap->length),
           keydown);
  }
  ZxValue frame = zx_ui_get(props, "onFrame");
  if (frame.type == ZX_FUNCTION) {
    zx_frames_add(&zx_ui.frames, id, (int)zx_ui.events.heap->length);
    zx_set(zx_ui.runtime, zx_ui.events, zx_number((double)zx_ui.events.heap->length),
           frame);
  }
  ZxValue cancel = zx_ui_get(props, "onCancel");
  if (cancel.type == ZX_FUNCTION) {
    node->cancel_event = (int)zx_ui.events.heap->length;
    zx_set(zx_ui.runtime, zx_ui.events, zx_number((double)zx_ui.events.heap->length),
           cancel);
  }
  ZxValue dismiss = zx_ui_get(props, "onDismiss");
  node->dismiss_event = 0xffff;
  if (dismiss.type == ZX_FUNCTION) {
    node->dismiss_event = (int)zx_ui.events.heap->length;
    zx_set(zx_ui.runtime, zx_ui.events, zx_number((double)zx_ui.events.heap->length),
           dismiss);
  }
  ZxValue input = zx_ui_get(props, "onInput");
  if (input.type == ZX_FUNCTION) {
    node->input_event = (int)zx_ui.events.heap->length;
    zx_set(zx_ui.runtime, zx_ui.events, zx_number((double)zx_ui.events.heap->length),
           input);
  }
  ZxValue selection = zx_ui_get(props, "onSelectionChange");
  if (selection.type == ZX_FUNCTION) {
    node->selection_event = (int)zx_ui.events.heap->length;
    zx_set(zx_ui.runtime, zx_ui.events, zx_number((double)zx_ui.events.heap->length),
           selection);
  }
  ZxValue change = zx_ui_get(props, "onChange");
  if (change.type == ZX_FUNCTION) {
    node->change_event = (int)zx_ui.events.heap->length;
    zx_set(zx_ui.runtime, zx_ui.events, zx_number((double)zx_ui.events.heap->length),
           change);
  }
}
