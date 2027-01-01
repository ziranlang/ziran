#include "internal.h"
#include "../../ui/css/color.h"
#include "../../ui/css/font.h"
#include "../styles.h"
#include "../../ui/svg.h"
#include "../../ui/gauge.h"
#include "../../ui/scene3d.h"
#include "../scene3d_values.h"
#include <math.h>
#include <limits.h>
#include <errno.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static ZxValue *evaluations;
static size_t evaluation_count, evaluation_capacity, evaluation_base;
static size_t *evaluation_slots, slot_capacity, indexed_until;
static ZxRoots evaluation_roots;
static int evaluating;

void zx_ui_evaluations_open(void) {
  evaluation_count = evaluation_base = indexed_until = 0;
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
  indexed_until = 0;
  return previous;
}

void zx_ui_evaluations_leave(size_t previous) {
  evaluation_count = evaluation_base;
  evaluation_roots.count = evaluation_count;
  evaluation_base = previous;
  indexed_until = 0;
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

/* The root array holds function/result pairs. Index their odd result offsets
 * so zero is empty, and a growing root array never invalidates the slots. */
static size_t *evaluation_slot(ZxHeap *function) {
  uintptr_t key = (uintptr_t)function >> 3;
  size_t mask = slot_capacity - 1;
  size_t slot = (key ^ (key >> 9)) & mask;
  while (evaluation_slots[slot] &&
         evaluations[evaluation_slots[slot] - 1].heap != function) {
    slot = (slot + 1) & mask;
  }
  return &evaluation_slots[slot];
}

static size_t evaluation_lookup(ZxHeap *function) {
  /* Most layout scopes have only a few bindings. A retained scene can have
   * hundreds in the same scope. Keep the table at most half full. */
  if (evaluation_count - evaluation_base < 32) {
    for (size_t i = evaluation_base; i < evaluation_count; i += 2) {
      if (evaluations[i].heap == function) {
        return i + 1;
      }
    }
    return 0;
  }
  if (slot_capacity < evaluation_count - evaluation_base) {
    size_t *slots = realloc(evaluation_slots, evaluation_capacity * sizeof *slots);
    if (!slots) {
      zx_error("out of memory");
    }
    slot_capacity = evaluation_capacity;
    evaluation_slots = slots;
    indexed_until = 0;
  }
  if (!indexed_until) {
    memset(evaluation_slots, 0, slot_capacity * sizeof *evaluation_slots);
    indexed_until = evaluation_base;
  }
  for (; indexed_until < evaluation_count; indexed_until += 2) {
    size_t *slot = evaluation_slot(evaluations[indexed_until].heap);
    if (!*slot) {
      *slot = indexed_until + 1;
    }
  }
  return *evaluation_slot(function);
}

unsigned long zx_ui_reads;

ZxValue zx_ui_evaluate(ZxValue value) {
  if (value.type != ZX_FUNCTION) {
    return value;
  }
  zx_ui_reads++;
  if (!evaluating) {
    return zx_call(zx_ui.runtime, value, NULL, 0);
  }
  size_t found = evaluation_lookup(value.heap);
  if (found) {
    return evaluations[found];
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
  if (!strcmp(s, "transparent")) {
    free(s);
    return STYLE_TRANSPARENT;
  }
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

int css_font_set(int font, int setting) {
  return css_font_stack_set(font, setting, &zx_ui.bundle->nfontstacks,
                            zx_ui.bundle->fontstack_len, zx_ui.bundle->fontstacks);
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
    /* Range controls replace SEM_VALUE with their normalized string. Other
       attributes are immutable and share the current style arena. */
    a->str = key == SEM_VALUE ? zx_ui_text_value(value)
                              : zx_css_text(zx_ui.runtime, zx_ui_evaluate(value));
  }
}

/* Each bit represents a field in declaration order. Collisions must be
 * checked against the exact name before a property is used. */
static unsigned field_bucket(unsigned first, unsigned last, size_t length) {
  return (first + 3 * last + 7 * length) & 127;
}

static uint32_t field_candidates(ZxValue props, ZxUiFieldIndex *index,
                                 const ZxUiField *fields, size_t count, size_t *slots) {
  if (!index->ready) {
    for (size_t i = 0; i < count; i++) {
      const char *name = fields[i].name;
      size_t length = strlen(name);
      unsigned slot = field_bucket(name[0], name[length - 1], length);
      index->buckets[slot] |= UINT32_C(1) << i;
    }
    index->ready = 1;
  }
  uint32_t mask = 0;
  for (size_t i = 0; i < props.heap->length; i++) {
    ZxValue key = props.heap->keys[i];
    if (key.type != ZX_STRING || !key.heap->length) {
      continue;
    }
    size_t length = key.heap->length;
    if (slots && (length < 2 || key.heap->text[0] != 'o' || key.heap->text[1] != 'n')) {
      continue;
    }
    unsigned bucket =
        field_bucket(key.heap->text[0], key.heap->text[length - 1], length);
    uint32_t matches = index->buckets[bucket];
    if (!slots) {
      mask |= matches;
      continue;
    }
    /* Handlers do not run during registration. Resolve collisions once and
     * remember the first property with each name, including non-functions. */
    for (matches &= ~mask; matches; matches &= matches - 1) {
      unsigned bit = __builtin_ctz(matches);
      if (zx_ui_key_is(key, fields[bit].name)) {
        slots[bit] = i;
        mask |= UINT32_C(1) << bit;
        break;
      }
    }
  }
  return mask;
}

const ZxUiField *zx_ui_next_field(ZxUiFields *cursor, ZxValue props,
                                  ZxUiFieldIndex *index, const ZxUiField *fields,
                                  size_t count) {
  while (cursor->next < count) {
    size_t base = cursor->next & ~(size_t)31;
    /* A reactive field may append properties. Resume after the last field, so
     * even aliases are evaluated in their original order and only once. */
    if (cursor->next == base || cursor->length != props.heap->length) {
      cursor->length = props.heap->length;
      size_t n = count - base < 32 ? count - base : 32;
      cursor->mask = field_candidates(props, &index[base / 32], fields + base, n, NULL);
      cursor->mask &= UINT32_MAX << (cursor->next - base);
    }
    if (cursor->mask) {
      size_t i = base + __builtin_ctz(cursor->mask);
      cursor->mask &= cursor->mask - 1;
      cursor->next = i + 1;
      return &fields[i];
    }
    cursor->next = base + 32;
  }
  return NULL;
}

/* HTML integer attributes accept a signed decimal prefix after ASCII space.
 * Invalid or overflowing values leave the element's default intact. */
static int list_integer(ZxValue props, const char *name, int *out) {
  ZxValue value = zx_ui_evaluate(zx_ui_get(props, name));
  if (value.type == ZX_NUMBER) {
    if (!isfinite(value.number) || value.number < INT_MIN || value.number > INT_MAX) {
      return 0;
    }
    *out = (int)value.number;
    return 1;
  }
  if (value.type != ZX_STRING) {
    return 0;
  }
  char *text = zx_ui_text_value(value);
  char *start = text;
  while (*start == ' ' || *start == '\t' || *start == '\n' || *start == '\r' ||
         *start == '\f') {
    start++;
  }
  char *digits = start;
  if (*digits == '-' || *digits == '+') {
    digits++;
  }
  if (*digits < '0' || *digits > '9') {
    free(text);
    return 0;
  }
  errno = 0;
  long parsed = strtol(start, NULL, 10);
  int valid = errno != ERANGE && parsed >= INT_MIN && parsed <= INT_MAX;
  if (valid) {
    *out = (int)parsed;
  }
  free(text);
  return valid;
}

static uint16_t textarea_dimension(ZxValue props, const char *name, uint16_t initial) {
  int value;
  if (!list_integer(props, name, &value) || value <= 0) {
    return initial;
  }
  return value < 32767 ? value : 32767;
}

/* A select of several choices takes the list of their values. */
static ZxValue select_values(Node *node, ZxValue list) {
  size_t count = list.heap->length;
  node->select_values = calloc(count ? count : 1, sizeof *node->select_values);
  if (!node->select_values) {
    zx_error("out of memory");
  }
  for (size_t i = 0; i < count; i++) {
    node->select_values[i] =
        zx_ui_text_value(zx_get(zx_ui.runtime, list, zx_number((double)i)));
    node->select_value_count = i + 1;
  }
  return zx_utf8(zx_ui.runtime, count ? node->select_values[0] : "");
}

/* The rows a list box shows. HTML gives its attribute as text. */
static int select_rows(const Node *node, ZxValue props) {
  ZxValue size = zx_ui_evaluate(zx_ui_get(props, "size"));
  double rows = size.type == ZX_NUMBER ? size.number : 0;
  if (size.type == ZX_STRING) {
    char *text = zx_ui_text_value(size);
    rows = strtod(text, NULL);
    free(text);
  }
  int many = ui_node_flag(node, SEM_MULTIPLE);
  return rows >= 2 || (many && rows >= 1) ? (int)fmin(rows, 32767) : many ? 4 : 0;
}

void zx_ui_semantics(Node *node, ZxValue props) {
  if (node->tag == UI_TAG_ol) {
    node->list_start_set = list_integer(props, "start", &node->list_start);
    ZxValue reversed = zx_ui_evaluate(zx_ui_get(props, "reversed"));
    node->list_reversed = reversed.type != ZX_VOID && reversed.type != ZX_NULL &&
                          (reversed.type != ZX_BOOLEAN || zx_truth(reversed));
  } else if (node->tag == UI_TAG_li) {
    node->list_value_set = list_integer(props, "value", &node->list_value);
  }
  /* Preserve evaluation order, including aliases that share a semantic key. */
  static const ZxUiField fields[] = {
      {"id", SEM_ID},
      {"role", SEM_ROLE},
      {"href", SEM_HREF},
      {"for", SEM_FOR},
      {"alt", SEM_ALT},
      {"title", SEM_TITLE},
      {"aria-label", SEM_ARIA_LABEL},
      {"aria-labelledby", SEM_ARIA_LABELLEDBY},
      {"aria-describedby", SEM_ARIA_DESCRIBEDBY},
      {"aria-details", SEM_ARIA_DETAILS},
      {"aria-disabled", SEM_ARIA_DISABLED},
      {"aria-checked", SEM_ARIA_CHECKED},
      {"aria-expanded", SEM_ARIA_EXPANDED},
      {"aria-selected", SEM_ARIA_SELECTED},
      {"aria-required", SEM_ARIA_REQUIRED},
      {"aria-hidden", SEM_ARIA_HIDDEN},
      {"aria-controls", SEM_ARIA_CONTROLS},
      {"aria-owns", SEM_ARIA_OWNS},
      {"aria-activedescendant", SEM_ARIA_ACTIVEDESCENDANT},
      {"value", SEM_VALUE},
      {"placeholder", SEM_PLACEHOLDER},
      {"name", SEM_NAME},
      {"type", SEM_TYPE},
      {"target", SEM_TARGET},
      {"rel", SEM_REL},
      {"lang", SEM_LANG},
      {"level", SEM_LEVEL},
      {"aria-valuenow", SEM_VALUENOW},
      {"aria-valuemin", SEM_VALUEMIN},
      {"aria-valuemax", SEM_VALUEMAX},
      {"aria-valuetext", SEM_VALUETEXT},
      {"aria-live", SEM_LIVE},
      {"aria-current", SEM_CURRENT},
      {"aria-pressed", SEM_PRESSED},
      {"aria-orientation", SEM_ORIENTATION},
      {"readonly", SEM_READONLY},
      {"disabled", SEM_DISABLED},
      {"checked", SEM_CHECKED},
      {"required", SEM_REQUIRED},
      {"htmlFor", SEM_FOR},
      {"maxLength", SEM_MAXLENGTH},
      {"minLength", SEM_MINLENGTH},
      {"min", SEM_MIN},
      {"max", SEM_MAX},
      {"step", SEM_STEP},
      {"pattern", SEM_PATTERN},
      {"autoComplete", SEM_AUTOCOMPLETE},
      {"inputMode", SEM_INPUTMODE},
      {"textSelection", SEM_TEXT_SELECTION},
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
      {"aria-haspopup", SEM_HASPOPUP},
      {"form", SEM_FORM},
      {"command", SEM_COMMAND},
      {"commandfor", SEM_COMMANDFOR},
      {"commandFor", SEM_COMMANDFOR},
      {"low", SEM_LOW},
      {"high", SEM_HIGH},
      {"optimum", SEM_OPTIMUM},
      {"autoCapitalize", SEM_AUTOCAPITALIZE},
      {"autocapitalize", SEM_AUTOCAPITALIZE},
      {"autoCorrect", SEM_AUTOCORRECT},
      {"autocorrect", SEM_AUTOCORRECT},
      {"enterKeyHint", SEM_ENTERKEYHINT},
      {"enterkeyhint", SEM_ENTERKEYHINT},
      {"aria-description", SEM_ARIA_DESCRIPTION},
      {"aria-busy", SEM_ARIA_BUSY},
      {"accessible", SEM_ACCESSIBLE},
      {"closedby", SEM_CLOSEDBY},
      {"closedBy", SEM_CLOSEDBY},
      {"initialFocus", SEM_INITIAL_FOCUS},
      {"nativeView", SEM_NATIVE_VIEW},
      {"editorOptions", SEM_EDITOR_OPTIONS},
  };

  enum { count = sizeof fields / sizeof *fields };

  static ZxUiFieldIndex index[(count + 31) / 32];
  ZxUiFields cursor = {0};
  const ZxUiField *field;
  while ((field = zx_ui_next_field(&cursor, props, index, fields, count))) {
    int key = field->key;
    ZxValue value = zx_ui_evaluate(zx_ui_get(props, field->name));
    /* A reactive property can itself produce a getter. Resolve disabled
     * before choosing the semantic type, or false becomes the string "false"
     * and the control stays disabled. */
    if (key == SEM_DISABLED && value.type == ZX_FUNCTION) {
      value = zx_ui_evaluate(value);
    }
    if (key == SEM_VALUE && node->tag == UI_TAG_select && value.type == ZX_ARRAY) {
      value = select_values(node, value);
    }
    if ((value.type == ZX_NULL || value.type == ZX_BOOLEAN) &&
        (key == SEM_FORM || (key == SEM_VALUE && ui_gauge_kind(node)))) {
      value = zx_truth(value) ? zx_utf8(zx_ui.runtime, "") : zx_void();
    }
    zx_ui_sem(node, key, value);
  }

  if (node->tag == UI_TAG_textarea) {
    node->text_rows = textarea_dimension(props, "rows", 2);
    node->text_cols = textarea_dimension(props, "cols", 20);
  }
  if (node->tag == UI_TAG_select) {
    node->select_rows = select_rows(node, props);
  } else if (node->tag == UI_TAG_option || node->tag == UI_TAG_optgroup) {
    const Node *parent = node->parent >= 0 ? &zx_ui.bundle->node[node->parent] : NULL;
    node->select_listed = parent && (parent->select_rows || parent->select_listed);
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
  static unsigned short tags[128];
  unsigned slot = 0;
  if (name.type == ZX_STRING && name.heap->length) {
    size_t length = name.heap->length;
    slot = field_bucket(name.heap->text[0], name.heap->text[length - 1], length);
    int cached = tags[slot];
    if (cached &&
        key_matches(name, ui_elements[cached].name, ui_elements[cached].length)) {
      return cached;
    }
  }
  for (int tag = 1; tag < UI_TAG_LIMIT; tag++) {
    const UiElement *element = &ui_elements[tag];
    if (key_matches(name, element->name, element->length)) {
      tags[slot] = tag;
      return tag;
    }
  }
  zx_error("unsupported UI element %s", zx_ui_text_value(name));
}

void zx_ui_svg_properties(Node *node, const char *name, ZxValue props) {
  node->svg = svg_create(name);
  if (node->svg) {
    /* The CSS pass needs these strings too. The attribute parser copies any
       data it retains, so both passes can use the same frame storage. */
    for (size_t i = 0; i < props.heap->length; i++) {
      const char *key = zx_css_text(zx_ui.runtime, zx_ui_evaluate(props.heap->keys[i]));
      if (strncmp(key, "on", 2) && strcmp(key, "children") && strcmp(key, "ref") &&
          strcmp(key, "key") && strcmp(key, "viewTransition") &&
          strcmp(key, "viewTransitionTypes") && strcmp(key, "portal")) {
        ZxValue v = zx_ui_evaluate(props.heap->items[i]);
        if (v.type != ZX_VOID && v.type != ZX_NULL) {
          svg_attribute(node->svg, key, zx_css_text(zx_ui.runtime, zx_ui_evaluate(v)));
        }
      }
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

void zx_ui_scene3d_properties(Node *node, const char *name, ZxValue props, int reuse) {
  ZxScene3dValues values = {zx_ui.runtime, NULL, scene3d_evaluate, scene3d_image_value};
  if (reuse) {
    scene3d_reset_transform(node->scene3d);
    zx_scene3d_apply(&values, node->scene3d, props);
  } else {
    node->scene3d = zx_scene3d_properties(&values, name, props);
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
  if (source.type == ZX_VOID || source.type == ZX_NULL) {
    node->image = (AppImage){0};
  } else if (source.type == ZX_STRING) {
    char *url = zx_ui_text_value(source);
    CssResource file;
    if (zx_ui_site_resource(NULL, url, &file) && !strncmp(file.mime, "image/", 6)) {
      node->image = (AppImage){.bytes = file.bytes,
                               .length = file.length,
                               .mime = file.mime,
                               .resource = file.index};
      node->image_url = zx_css_text(zx_ui.runtime, source);
    } else {
      node->image = (AppImage){0};
      node->image_url = zx_css_text(zx_ui.runtime, source);
      node->image_failed = 1;
    }
    free(url);
  } else if (!zx_ui_image_resource(source, &node->image)) {
    zx_error("img src must be an image resource or a live image handle");
  }
  node->image.live_frame = zx_ui_get(props, "onFrame").type != ZX_VOID;
  double fade = zx_ui_numeric(props, "fadeDuration", 0);
  node->image.fade = (unsigned short)fmin(fmax(fade, 0), USHRT_MAX);
  double blur = zx_ui_numeric(props, "imageBlur", 0);
  node->image.blur = (unsigned short)fmin(fmax(blur, 0), USHRT_MAX);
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

void zx_ui_request_page_preloads(ZxPagePreloads *request) {
  request->count = 0;
  zx_ui.page_preloads = request;
}

// Resolve hints once, while JSX is being evaluated. The host only receives
// package indices. Never retain JSX values or run providers on a worker.
static void page_preloads(ZxValue props) {
  ZxValue images = zx_ui_evaluate(zx_ui_get(props, "preloadImages"));
  if (images.type != ZX_ARRAY) {
    return;
  }
  ZxPagePreloads *request = zx_ui.page_preloads;
  zx_ui.page_preloads = NULL;
  size_t capacity = sizeof request->ids / sizeof *request->ids;
  for (size_t i = 0; i < images.heap->length && i < capacity; i++) {
    AppImage image;
    if (!zx_ui_image_resource(images.heap->items[i], &image) || image.resource < 0) {
      continue;
    }
    int j = 0;
    while (j < request->count && request->ids[j] != image.resource) {
      j++;
    }
    if (j == request->count) {
      request->ids[request->count++] = image.resource;
    }
  }
}

static void bind_scroll_rules(Node *node, ZxValue rules) {
  node->scroll_rules = EVENT_ENTRY;
  node->scroll_locked = node->scroll_yields = node->scroll_pulls = 0;
  node->bar_stays = node->focus_rests = 0;
  node->fade[0] = node->fade[1] = 0;
  if (rules.type == ZX_OBJECT) {
    node->scroll_rules = (int)zx_ui.events.heap->length;
    zx_set(zx_ui.runtime, zx_ui.events, zx_number(node->scroll_rules), rules);
    node->scroll_locked = zx_truth(zx_ui_evaluate(zx_ui_get(rules, "scrollLocked")));
    node->scroll_yields = zx_truth(zx_ui_evaluate(zx_ui_get(rules, "scrollYields")));
    node->scroll_pulls = zx_truth(zx_ui_evaluate(zx_ui_get(rules, "scrollPulls")));
    node->bar_stays = zx_truth(zx_ui_evaluate(zx_ui_get(rules, "barStays")));
    node->focus_rests = zx_truth(zx_ui_evaluate(zx_ui_get(rules, "focusRests")));
    ZxValue start = zx_ui_evaluate(zx_ui_get(rules, "fadeStart"));
    ZxValue end = zx_ui_evaluate(zx_ui_get(rules, "fadeEnd"));
    node->fade[0] = start.type == ZX_NUMBER ? fmaxf(0, (float)start.number) : 0;
    node->fade[1] = end.type == ZX_NUMBER ? fmaxf(0, (float)end.number) : 0;
  }
}

void zx_ui_bind_events(Node *node, ZxValue props, int id) {
  ZxValue threshold = zx_ui_evaluate(zx_ui_get(props, "swipeThreshold"));
  node->swipe_threshold = threshold.type == ZX_NUMBER ? (int)threshold.number : 0;
  // A one-slide or reduced-motion carousel still owns packaged previews.
  // Use the same image cache without enabling a horizontal gesture.
  node->page_artwork =
      node->swipe_threshold > 0 || (threshold.type == ZX_NUMBER &&
                                    zx_ui_get(props, "preloadImages").type != ZX_VOID);
  if (node->page_artwork && zx_ui.page_preloads) {
    page_preloads(props);
  }
  node->pointer_middle = zx_truth(zx_ui_get(props, "pointerMiddle"));
  ZxValue yields = zx_ui_evaluate(zx_ui_get(props, "pointerYields"));
  node->pointer_yields = EVENT_ENTRY;
  if (zx_truth(yields)) {
    node->pointer_yields = (int)zx_ui.events.heap->length;
    zx_set(zx_ui.runtime, zx_ui.events, zx_number(node->pointer_yields), yields);
  }
  ZxValue actions = zx_ui_get(props, "accessibilityActions");
  node->access_actions = EVENT_ENTRY;
  if (actions.type == ZX_OBJECT) {
    node->access_actions = (int)zx_ui.events.heap->length;
    zx_set(zx_ui.runtime, zx_ui.events, zx_number(node->access_actions), actions);
  }
  bind_scroll_rules(node, zx_ui_evaluate(zx_ui_get(props, "scrollRules")));
  node->sticky_pushed = zx_ui_numeric(props, "stickyPushed", 0);
  ZxValue chosen = zx_ui_evaluate(zx_ui_get(props, "selectionColor"));
  if (chosen.type == ZX_STRING) {
    char *text = zx_ui_text_value(chosen);
    unsigned color, opacity;
    const Style none = {0};
    if (css_color(text, &none, &none, &color, &opacity)) {
      node->selection_style = 4;
      node->selection_bg = (unsigned)style_background_color(color, opacity);
    }
    free(text);
  }
  ZxValue detail = zx_ui_evaluate(zx_ui_get(props, "layoutDetail"));
  node->layout_detail =
      detail.type == ZX_STRING && detail.heap->length ? detail.heap->text[0] : 0;
  ZxValue fit = zx_ui_evaluate(zx_ui_get(props, "textFit"));
  node->text_fit = fit.type == ZX_NUMBER && fit.number > 0 ? (float)fit.number : 0;
  ZxValue slop = zx_ui_evaluate(zx_ui_get(props, "pressSlop"));
  for (size_t i = 0; slop.type == ZX_ARRAY && i < 4 && i < slop.heap->length; i++) {
    ZxValue side = slop.heap->items[i];
    node->press_slop[i] = side.type == ZX_NUMBER ? (short)side.number : 0;
  }
  node->dismiss_event = EVENT_ENTRY;
  // Keep declaration order even when the props arrive in another order.
  static const ZxUiField events[] = {
      {"onPointerDown", offsetof(Node, pointer_event[0])},
      {"onPointerMove", offsetof(Node, pointer_event[1])},
      {"onPointerUp", offsetof(Node, pointer_event[2])},
      {"onPointerCancel", offsetof(Node, pointer_event[3])},
      {"onPointerEnter", offsetof(Node, pointer_event[4])},
      {"onPointerLeave", offsetof(Node, pointer_event[5])},
      {"onPinch", offsetof(Node, pinch_event)},
      {"onWheel", offsetof(Node, wheel_event)},
      {"onScroll", offsetof(Node, scroll_event)},
      {"onScrollLayout", offsetof(Node, scroll_layout_event)},
      {"onScrollPhase", offsetof(Node, scroll_phase_event)},
      {"onLayout", offsetof(Node, layout_event)},
      {"onClick", offsetof(Node, event)},
      {"onSubmit", offsetof(Node, submit_event)},
      {"onToggle", offsetof(Node, toggle_event)},
      {"onContextMenu", offsetof(Node, context_event)},
      {"onKeyDown", offsetof(Node, key_event)},
      {"onDocumentKeyDown", offsetof(Node, document_key_event)},
      {"onClickOutside", offsetof(Node, outside_event)},
      {"onFrame", -1},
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
      {"onError", offsetof(Node, error_event)},
  };

  enum { count = sizeof events / sizeof *events };

  _Static_assert(count <= 32, "event field mask overflow");
  static ZxUiFieldIndex index;
  size_t slots[count];
  uint32_t mask = field_candidates(props, &index, events, count, slots);
  int evaluated = 0;
  for (; mask; mask &= mask - 1) {
    unsigned bit = __builtin_ctz(mask);
    const ZxUiField *field = &events[bit];
    ZxValue handler =
        evaluated ? zx_ui_get(props, field->name) : props.heap->items[slots[bit]];
    if (handler.type != ZX_FUNCTION) {
      continue;
    }
    int event = (int)zx_ui.events.heap->length;
    zx_set(zx_ui.runtime, zx_ui.events, zx_number(event), handler);
    if (field->key < 0) {
      /* Frame metadata can run application code and change the remaining props. */
      evaluated = 1;
      int types_slot = EVENT_ENTRY;
      ZxValue types = zx_ui_evaluate(zx_ui_get(props, "viewTransitionTypes"));
      if (types.type == ZX_ARRAY && types.heap->length > 0) {
        types_slot = (int)zx_ui.events.heap->length;
        zx_set(zx_ui.runtime, zx_ui.events, zx_number(types_slot), types);
      }
      ZxValue background = zx_ui_evaluate(zx_ui_get(props, "data-background-frames"));
      zx_frames_add_transition(&zx_ui.frames, id, event, types_slot,
                               zx_ui_key_is(background, "true"));
      zx_ui.frames.items[zx_ui.frames.count - 1].tells =
          zx_ui_key_is(zx_ui_evaluate(zx_ui_get(props, "data-frame-tells")), "true");
      zx_ui_ahead_read(id, props);
    } else {
      *(int *)((char *)node + field->key) = event;
    }
  }
}
