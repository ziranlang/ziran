#include "odf.h"
#include "../../modules/spreadsheet/xml.h"
#include "../../modules/text/regex.h"

typedef enum {
  PAT_REF,
  PAT_ATTRIBUTE,
  PAT_ELEMENT,
  PAT_GROUP,
  PAT_INTERLEAVE,
  PAT_MIXED,
  PAT_CHOICE,
  PAT_OPTIONAL,
  PAT_ONEORMORE,
  PAT_ZEROORMORE,
  PAT_DATA,
  PAT_VALUE,
  PAT_EMPTY,
  PAT_TEXT,
  PAT_LIST
} Operation;

typedef struct {
  Operation op;
  /* REF holds its target pattern and schema number directly. Other patterns
   * address a slice of arguments. */
  uint16_t first, count;
  const char *value;
} Pattern;

#include "odf_grammar.h"

/* Preorder records. Attributes immediately follow their owner. Offsets stay
 * valid while the string store grows. A zero name indicates character data. */
typedef struct {
  size_t name, value;
  unsigned attributes, end;
} Node;

typedef struct {
  Node *nodes;
  XmlText strings;
  unsigned budget;
} Fragment;

typedef struct {
  unsigned owner, pos, end, used;
  uint64_t attributes[XML_ATTRIBUTES / 64];
  const char *scalar;
  bool list, mixed;
} Cursor;

static size_t qualified(XmlText *out, int space, size_t address, const char *name) {
  size_t offset = out->length;
  if (space > 0) {
    xml_put(out, spaces[space - 1].prefix);
  } else if (space == XML_UNKNOWN && address == SIZE_MAX) {
    xml_put(out, "xml");
  }
  xml_put(out, ":");
  xml_put_bytes(out, name, strlen(name) + 1);
  return offset;
}

static bool parse(Fragment *f, XmlReader *xml, size_t capacity) {
  unsigned parents[XML_DEPTH], count = 0;
  bool adjacent_text = false;
  xml_put_bytes(&f->strings, "", 1);
  for (;;) {
    XmlEvent event = xml_next(xml);
    if (event == XML_FAILED || f->strings.failed) {
      return false;
    }
    if (event == XML_END) {
      return count && f->nodes[0].end == count;
    }
    if (event != XML_TEXT) {
      adjacent_text = false;
    }
    if (event == XML_CLOSE) {
      f->nodes[parents[xml->depth]].end = count;
    } else if (event == XML_OPEN) {
      if (count + 1 + xml->attribute_count > capacity) {
        return false;
      }
      parents[xml->depth - 1] = count;
      Node *n = &f->nodes[count++];
      n->name = qualified(&f->strings, xml->space, xml->element_address, xml->name);
      n->attributes = xml->attribute_count;
      for (int i = 0; i < xml->attribute_count; i++) {
        XmlAttribute *a = &xml->attributes[i];
        Node *field = &f->nodes[count++];
        field->name =
            qualified(&f->strings, a->space, a->address, xml->store.text + a->name);
        field->value = f->strings.length;
        xml_put_bytes(&f->strings, xml->store.text + a->value, a->length + 1);
      }
    } else if (event == XML_TEXT && xml->depth) {
      if (count >= capacity) {
        return false;
      }
      if (adjacent_text) {
        f->strings.length--;
      } else {
        f->nodes[count].value = f->strings.length;
        count++;
        f->nodes[count - 1].end = count;
      }
      adjacent_text = true;
      xml_put_bytes(&f->strings, xml->text, xml->text_length);
      xml_put_bytes(&f->strings, "", 1);
    }
  }
}

static bool named(const char *choices, const char *name) {
  if (*choices == '*') {
    return true;
  }
  size_t length = strlen(name);
  while (*choices) {
    size_t n = strcspn(choices, "|");
    if (n == length && !memcmp(choices, name, n)) {
      return true;
    }
    choices += n;
    if (*choices) {
      choices++;
    }
  }
  return false;
}

static bool lexical(const Pattern *p, const char *value, size_t length) {
  if (p->op == PAT_TEXT) {
    return true;
  }
  if (p->op == PAT_VALUE) {
    return strlen(p->value) == length && !memcmp(value, p->value, length);
  }
  if (!*p->value) {
    return true;
  }
  ZxRegex *regex = zx_regex_compile(p->value, strlen(p->value), 0, NULL);
  if (!regex) {
    return false;
  }
  ZxRegexMatch match;
  bool ok = zx_regex_search(regex, value, length, 0, 1, 1, &match) > 0;
  zx_regex_free(regex);
  return ok;
}

static bool consume(Fragment *, Cursor *, unsigned, unsigned);

static bool sequence(Fragment *f, Cursor *c, const Pattern *p, unsigned depth) {
  for (unsigned i = 0; i < p->count; i++) {
    if (!consume(f, c, arguments[p->first + i], depth)) {
      return false;
    }
  }
  return true;
}

static bool content(Fragment *f, unsigned owner, const Pattern *p, unsigned depth) {
  Node *n = &f->nodes[owner];
  Cursor c = {.owner = owner, .pos = owner + 1 + n->attributes, .end = n->end};
  return sequence(f, &c, p, depth) && c.pos == c.end && c.used == n->attributes;
}

static bool advanced(const Cursor *before, const Cursor *after) {
  return before->pos != after->pos || before->used != after->used ||
         before->scalar != after->scalar;
}

static bool match_pattern(Fragment *f, Cursor *c, const Pattern *p, unsigned depth) {
  const char *strings = f->strings.text;
  Node *node = c->pos < c->end ? &f->nodes[c->pos] : NULL;
  switch (p->op) {
  case PAT_REF:
    return consume(f, c, p->first, depth);
  case PAT_ATTRIBUTE:
    if (c->scalar) {
      return false;
    }
    for (unsigned i = 0; i < f->nodes[c->owner].attributes; i++) {
      if (!f->budget) {
        return false;
      }
      f->budget--;
      uint64_t bit = UINT64_C(1) << (i % 64);
      Node *a = &f->nodes[c->owner + 1 + i];
      if ((c->attributes[i / 64] & bit) || !named(p->value, strings + a->name)) {
        continue;
      }
      Cursor field = {.scalar = strings + a->value};
      if (p->count &&
          (!sequence(f, &field, p, depth) || (field.scalar && *field.scalar))) {
        return false;
      }
      c->attributes[i / 64] |= bit;
      c->used++;
      return true;
    }
    return false;
  case PAT_ELEMENT:
    if (!node || !node->name || !named(p->value, strings + node->name) ||
        !content(f, c->pos, p, depth)) {
      return false;
    }
    c->pos = node->end;
    while (c->mixed && c->pos < c->end && !f->nodes[c->pos].name) {
      c->pos++;
    }
    return true;
  case PAT_EMPTY:
    return true;
  case PAT_GROUP:
  case PAT_INTERLEAVE:
    return sequence(f, c, p, depth);
  case PAT_MIXED: {
    bool previous = c->mixed;
    c->mixed = true;
    while (c->pos < c->end && !f->nodes[c->pos].name) {
      c->pos++;
    }
    bool matched = sequence(f, c, p, depth);
    c->mixed = previous;
    return matched;
  }
  case PAT_CHOICE: {
    bool nullable = false;
    for (unsigned i = 0; i < p->count; i++) {
      Cursor trial = *c;
      if (!consume(f, &trial, arguments[p->first + i], depth)) {
        continue;
      }
      if (advanced(c, &trial)) {
        *c = trial;
        return true;
      }
      nullable = true;
    }
    return nullable;
  }
  case PAT_OPTIONAL:
  case PAT_ONEORMORE:
  case PAT_ZEROORMORE: {
    bool matched = false;
    do {
      Cursor trial = *c;
      if (!sequence(f, &trial, p, depth)) {
        break;
      }
      matched = true;
      if (!advanced(c, &trial)) {
        break;
      }
      *c = trial;
    } while (p->op != PAT_OPTIONAL);
    return matched || p->op != PAT_ONEORMORE;
  }
  case PAT_LIST:
  case PAT_TEXT:
  case PAT_DATA:
  case PAT_VALUE: {
    const char *value = c->scalar;
    if (!value && node && !node->name) {
      value = strings + node->value;
    }
    if (!value) {
      return p->op == PAT_TEXT || (p->op != PAT_LIST && lexical(p, "", 0));
    }
    if (p->op == PAT_LIST) {
      Cursor items = {.scalar = value + strspn(value, " \t\r\n"), .list = true};
      if (!sequence(f, &items, p, depth) || (items.scalar && *items.scalar)) {
        return false;
      }
    } else {
      size_t length = c->list ? strcspn(value, " \t\r\n") : strlen(value);
      if (!lexical(p, value, length)) {
        return false;
      }
      if (c->list) {
        value += length;
        value += strspn(value, " \t\r\n");
        c->scalar = *value ? value : NULL;
        return true;
      }
    }
    if (c->scalar) {
      c->scalar = NULL;
    } else {
      c->pos++;
    }
    return true;
  }
  }
  return false;
}

static bool consume(Fragment *f, Cursor *c, unsigned index, unsigned depth) {
  if (depth >= 128 || !f->budget) {
    return false;
  }
  f->budget--;
  return match_pattern(f, c, &grammar[index], depth + 1);
}

bool odf_check_fragment(bool manifest, const char *production, const void *bytes,
                        size_t length) {
  if (!production || !bytes || !length || length > 1024 * 1024) {
    return false;
  }
  const Pattern *p = grammar;
  while (p->op == PAT_REF && (p->count != manifest || strcmp(production, p->value))) {
    p++;
  }
  if (p->op != PAT_REF) {
    return false;
  }
  XmlReader *xml = malloc(sizeof(*xml));
  if (!xml) {
    return false;
  }
  size_t capacity = length < 65536 ? length : 65536;
  Fragment f = {.nodes = calloc(capacity, sizeof(Node)), .budget = 100000};
  xml_start(xml, bytes, length, spaces);
  bool ok = f.nodes && parse(&f, xml, capacity) &&
            content(&f, 0, &grammar[p->first], 0) && f.budget;
  xml_finish(xml);
  free(xml);
  free(f.nodes);
  xml_free(&f.strings);
  return ok;
}
