#include "ooxml_fragment.h"
#include "../../modules/spreadsheet/xml.h"
#include "../../modules/text/regex.h"

/* Local members refer to named models by index. Model zero is reserved for
 * imported fields without a local declaration. */
typedef enum {
  F_ALTERNATIVE,
  F_ANY,
  F_ANY_ATTRIBUTE,
  F_ATTR,
  F_CHILD,
  F_CONTENT,
  F_ENUMERATION,
  F_LENGTH,
  F_MAXEXCLUSIVE,
  F_MAXINCLUSIVE,
  F_MAXLENGTH,
  F_MINEXCLUSIVE,
  F_MININCLUSIVE,
  F_MINLENGTH,
  F_PATTERN,
  F_REQUIRED
} FieldKind;

typedef struct {
  int space;
  const char *value;
  FieldKind kind;
  uint16_t target;
} Member;

typedef enum {
  M_ATTRIBUTE,
  M_ELEMENT,
  M_LEXICAL,
  M_LIST,
  M_OBJECT,
  M_RESTRICTION,
  M_UNION
} ModelKind;

typedef struct {
  int space;
  const char *name;
  ModelKind kind;
  uint16_t base, start, count;
  const char *pattern;
} Model;

#ifdef GNUMERIC_MODELS
#include "gnumeric_models.h"
#else
#include "ooxml_models.h"
#endif

static int space_id(const char *uri) {
  for (const XmlSpace *s = spaces; s->address; s++) {
    if (!strcmp(uri, s->address)) {
      return s->number;
    }
  }
  return XML_UNKNOWN;
}

static bool matches(const char *pattern, const char *value) {
  if (!*pattern) {
    return true;
  }
  ZxRegex *regex = zx_regex_compile(pattern, strlen(pattern), 0, NULL);
  if (!regex) {
    return false;
  }
  ZxRegexMatch match;
  bool ok = zx_regex_search(regex, value, strlen(value), 0, 1, 1, &match) > 0;
  zx_regex_free(regex);
  return ok;
}

static bool scalar(const Model *type, const char *value, unsigned depth) {
  if (!depth || !type) {
    return false;
  }
  const Member *begin = members + type->start;
  const Member *end = begin + type->count;
  if (type->kind == M_LEXICAL) {
    return matches(type->pattern, value);
  }
  if (type->kind == M_ATTRIBUTE || type->kind == M_ELEMENT) {
    return scalar(models + type->base, value, depth - 1);
  }
  if (type->kind == M_UNION) {
    for (const Member *m = begin; m < end; m++) {
      if (scalar(models + m->target, value, depth - 1)) {
        return true;
      }
    }
    return false;
  }
  if (type->kind == M_LIST) {
    while (*value) {
      value += strspn(value, " \t\r\n");
      if (!*value) {
        break;
      }
      size_t length = strcspn(value, " \t\r\n");
      char *item = malloc(length + 1);
      if (!item) {
        return false;
      }
      memcpy(item, value, length);
      item[length] = 0;
      bool ok = scalar(models + type->base, item, depth - 1);
      free(item);
      if (!ok) {
        return false;
      }
      value += length;
    }
    return true;
  }
  if (type->kind != M_RESTRICTION || !scalar(models + type->base, value, depth - 1)) {
    return false;
  }
  bool choices = false, found = false;
  for (const Member *m = begin; m < end; m++) {
    if (m->kind == F_ENUMERATION) {
      choices = true;
      if (!strcmp(value, m->value)) {
        found = true;
      }
    } else if (m->kind == F_PATTERN) {
      if (!matches(m->value, value)) {
        return false;
      }
    } else if (m->kind == F_LENGTH || m->kind == F_MAXLENGTH ||
               m->kind == F_MINLENGTH) {
      size_t length = 0;
      for (const unsigned char *p = (const unsigned char *)value; *p; p++) {
        if ((*p & 0xc0) != 0x80) {
          length++;
        }
      }
      if (!strcmp(models[type->base].name, "hexBinary")) {
        length /= 2;
      }
      size_t limit = (size_t)xml_integer(m->value, 0);
      if ((m->kind == F_LENGTH && length != limit) ||
          (m->kind == F_MINLENGTH && length < limit) ||
          (m->kind == F_MAXLENGTH && length > limit)) {
        return false;
      }
    } else {
      double number = strtod(value, NULL), limit = strtod(m->value, NULL);
      if ((m->kind == F_MININCLUSIVE && !(number >= limit)) ||
          (m->kind == F_MINEXCLUSIVE && !(number > limit)) ||
          (m->kind == F_MAXINCLUSIVE && !(number <= limit)) ||
          (m->kind == F_MAXEXCLUSIVE && !(number < limit))) {
        return false;
      }
    }
  }
  return !choices || found;
}

static int attribute_space(const XmlAttribute *a) {
  if (a->space == XML_UNKNOWN && a->address == SIZE_MAX) {
    return space_id("http://www.w3.org/XML/1998/namespace");
  }
  return a->space;
}

static const Member *member(const Model *model, int space, const char *name,
                            bool attribute) {
  const Member *wildcard = NULL;
  for (unsigned i = 0; i < model->count; i++) {
    const Member *m = members + model->start + i;
    if (m->kind == (attribute ? F_ANY_ATTRIBUTE : F_ANY) &&
        (!strcmp(m->value, "##any") ||
         (!strcmp(m->value, "##other") ? space != XML_NONE && space != model->space
                                       : m->space == space))) {
      wildcard = m;
    }
    if (attribute ? (m->kind != F_ATTR && m->kind != F_REQUIRED) : m->kind != F_CHILD) {
      continue;
    }
    if (m->space == space && !strcmp(m->value, name)) {
      return m;
    }
  }
  return wildcard;
}

static bool attributes(const XmlReader *x, const Model *model) {
  if (model->kind == M_ATTRIBUTE) {
    const char *value = xml_get(x, model->space, model->name);
    return x->attribute_count == 1 && value && scalar(model, value, 32);
  }
  if (model->kind != M_OBJECT) {
    return !x->attribute_count;
  }
  for (unsigned i = 0; i < model->count; i++) {
    const Member *m = members + model->start + i;
    if (m->kind == F_REQUIRED && !xml_get(x, m->space, m->value)) {
      return false;
    }
  }
  for (int i = 0; i < x->attribute_count; i++) {
    const XmlAttribute *attr = x->attributes + i;
    const Member *m =
        member(model, attribute_space(attr), x->store.text + attr->name, true);
    if (!m ||
        (m->target && !scalar(models + m->target, x->store.text + attr->value, 32))) {
      return false;
    }
  }
  return true;
}

/* The XML parser bounds nesting. Consume each subtree once, coalescing text
 * and CDATA for simple content without retaining a tree in memory. */
static bool consume(XmlReader *x, const Model *model) {
  if (model->kind == M_ELEMENT) {
    if (!xml_is(x, model->space, model->name)) {
      return false;
    }
    model = models + model->base;
  }
  if (!attributes(x, model)) {
    return false;
  }
  const Model *text = model;
  if (model->kind == M_OBJECT || model->kind == M_ATTRIBUTE) {
    text = NULL;
    for (unsigned i = 0; i < model->count; i++) {
      const Member *m = members + model->start + i;
      if (m->kind == F_CONTENT) {
        text = models + m->target;
      }
    }
  }
  if (text) {
    XmlText value = {0};
    XmlEvent event;
    while ((event = xml_next(x)) == XML_TEXT) {
      xml_put_bytes(&value, x->text, x->text_length);
    }
    bool ok = event == XML_CLOSE && !value.failed &&
              scalar(text, value.text ? value.text : "", 32);
    xml_free(&value);
    return ok;
  }
  for (;;) {
    XmlEvent event = xml_next(x);
    if (event == XML_CLOSE) {
      return true;
    }
    if (event == XML_TEXT) {
      continue;
    }
    if (event != XML_OPEN || model->kind != M_OBJECT) {
      return false;
    }
    const Member *m = member(model, x->space, x->name, false);
    if (!m || !(m->target ? consume(x, models + m->target) : xml_skip(x))) {
      return false;
    }
  }
}

int ooxml_check_fragment(const char *uri, const char *name, const void *xml,
                         size_t length) {
  if (!uri || !name || !xml || !length || length > 4u * 1024u * 1024u) {
    return 0;
  }
  int space = space_id(uri);
  const Model *model = NULL;
  for (size_t i = 1; i < sizeof models / sizeof *models; i++) {
    if (models[i].space == space && !strcmp(models[i].name, name)) {
      model = models + i;
      break;
    }
  }
  if (!model) {
    return 0;
  }
  XmlReader *x = calloc(1, sizeof *x);
  if (!x) {
    return 0;
  }
  xml_start(x, xml, length, spaces);
  bool ok = xml_next(x) == XML_OPEN && consume(x, model) && xml_next(x) == XML_END;
  xml_finish(x);
  free(x);
  return ok;
}
