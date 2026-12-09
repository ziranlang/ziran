#include "internal.h"
#include "../styles.h"
#include "../../ui/svg.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

const char *const zx_ui_tags[] = {
#define X(n, k, m, p, s) #n,
    ELEMENTS(X)
#undef X
};

ZxValue zx_ui_get(ZxValue value, const char *key) {
  return zx_get(zx_ui.runtime, value, zx_utf8(zx_ui.runtime, key));
}

ZxValue zx_ui_evaluate(ZxValue value) {
  return value.type == ZX_FUNCTION ? zx_call(zx_ui.runtime, value, NULL, 0) : value;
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

void zx_ui_image_properties(Node *node, ZxValue props) {
  ZxValue source = zx_ui_evaluate(zx_ui_get(props, "src"));
  ZxValue reference = zx_ui_get(source, "__ziranResource");
  ZxValue handle = zx_ui_get(source, "__ziranImage");
  if (handle.type == ZX_NUMBER && handle.number >= 1 && handle.number <= 2147483647 &&
      floor(handle.number) == handle.number && zx_ui.runtime->image_source) {
    node->image = (AppImage){.resource = -(int)handle.number,
                             .load = zx_ui.runtime->image_source,
                             .result = zx_ui.runtime->image_result,
                             .source = zx_ui.runtime->image_host};
  } else {
    if (reference.type != ZX_NUMBER || reference.number < 0 ||
        reference.number >= zx_ui.runtime->program.resource_count ||
        floor(reference.number) != reference.number) {
      zx_error("img src must be an image resource or a live image handle");
    }
    uint32_t index = (uint32_t)reference.number;
    ZxResource *resource = &zx_ui.runtime->program.resources[index];
    if (strcmp(resource->mime, "image/png") && strcmp(resource->mime, "image/webp")) {
      zx_error("unsupported image resource MIME type");
    }
    if (!resource->length) {
      zx_error("empty image resource");
    }
    node->image = (AppImage){.bytes = resource->bytes,
                             .length = resource->length,
                             .mime = resource->mime,
                             .resource = (int)index};
  }
  ZxValue tint = zx_ui_evaluate(zx_ui_get(props, "imageColor"));
  if (tint.type != ZX_VOID) {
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
