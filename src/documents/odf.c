#include "odf.h"
#include "../../modules/spreadsheet/xml.h"
#include "../../modules/zip/archive.h"

#include <stdlib.h>
#include <string.h>

#define NS "urn:oasis:names:tc:opendocument:xmlns:"
#define MIME "application/vnd.oasis.opendocument."

enum {
  OFFICE = 1,
  TEXT,
  DRAW,
  PRESENTATION,
  MANIFEST,
  TABLE,
  STYLE,
  FO,
  SVG,
  CHART,
  DR3D,
  SMIL
};

static const XmlSpace spaces[] = {{NS "office:1.0", "office", OFFICE},
                                  {NS "text:1.0", "text", TEXT},
                                  {NS "drawing:1.0", "draw", DRAW},
                                  {NS "presentation:1.0", "presentation", PRESENTATION},
                                  {NS "table:1.0", "table", TABLE},
                                  {NS "manifest:1.0", "manifest", MANIFEST},
                                  {NS "style:1.0", "style", STYLE},
                                  {NS "xsl-fo-compatible:1.0", "fo", FO},
                                  {NS "svg-compatible:1.0", "svg", SVG},
                                  {NS "chart:1.0", "chart", CHART},
                                  {NS "dr3d:1.0", "dr3d", DR3D},
                                  {NS "smil-compatible:1.0", "smil", SMIL},
                                  {NULL, NULL, 0}};

typedef struct Property {
  struct Property *next;
  char *key, *value;
  char group[];
} Property;

typedef struct Style {
  struct Style *next;
  Property *properties;
  char *name, *parent;
  char family[];
} Style;

enum { STYLE_BUCKETS = 1024 };

struct OdfStyles {
  Style *buckets[STYLE_BUCKETS];
  size_t count, properties;
};

static unsigned bucket(const char *family, const char *name) {
  unsigned hash = 0;
  for (; *family; family++) {
    hash = hash * 31 + (unsigned char)*family;
  }
  for (; *name; name++) {
    hash = hash * 31 + (unsigned char)*name;
  }
  return hash % STYLE_BUCKETS;
}

static const Style *find_style(const OdfDocument *doc, const char *family,
                               const char *name) {
  const Style *style = doc->styles->buckets[bucket(family, name)];
  for (; style; style = style->next) {
    if (!strcmp(style->family, family) && !strcmp(style->name, name)) {
      return style;
    }
  }
  return NULL;
}

const char *odf_style_property(const OdfDocument *doc, const char *family,
                               const char *name, const char *group, const char *key) {
  if (!doc || !doc->styles || !family || !group || !key) {
    return NULL;
  }
  /* Bound malformed cycles and excessive parent chains. */
  for (unsigned depth = 0; depth <= 64; depth++) {
    bool defaults = !name || !*name || depth == 64;
    const Style *style = find_style(doc, family, defaults ? "" : name);
    if (style) {
      for (const Property *p = style->properties; p; p = p->next) {
        if (!strcmp(p->group, group) && !strcmp(p->key, key)) {
          return p->value;
        }
      }
    }
    if (defaults) {
      break;
    }
    name = style ? style->parent : NULL;
  }
  return NULL;
}

static void free_styles(struct OdfStyles *styles) {
  if (!styles) {
    return;
  }
  for (size_t i = 0; i < STYLE_BUCKETS; i++) {
    Style *style = styles->buckets[i];
    while (style) {
      Style *next = style->next;
      while (style->properties) {
        Property *property = style->properties;
        style->properties = property->next;
        free(property);
      }
      free(style);
      style = next;
    }
  }
  free(styles);
}

static bool read_properties(struct OdfStyles *styles, Style *style, XmlReader *r) {
  for (int i = 0; i < r->attribute_count; i++) {
    const XmlAttribute *a = &r->attributes[i];
    if (a->space <= 0) {
      continue;
    }
    const XmlSpace *space = spaces;
    while (space->address && space->number != a->space) {
      space++;
    }
    if (!space->address || ++styles->properties > 262144) {
      return false;
    }
    const char *local = r->store.text + a->name;
    size_t group = strlen(r->name) + 1;
    size_t key = strlen(space->prefix) + strlen(local) + 2;
    Property *p = malloc(sizeof *p + group + key + a->length + 1);
    if (!p) {
      return false;
    }
    memcpy(p->group, r->name, group);
    p->key = p->group + group;
    strcpy(p->key, space->prefix);
    strcat(p->key, ":");
    strcat(p->key, local);
    p->value = p->key + key;
    memcpy(p->value, r->store.text + a->value, a->length + 1);
    p->next = style->properties;
    style->properties = p;
  }
  return xml_skip(r);
}

static bool read_styles(OdfDocument *doc, XmlReader *r) {
  if (!doc->styles) {
    doc->styles = calloc(1, sizeof *doc->styles);
    if (!doc->styles) {
      return false;
    }
  }
  int depth = r->depth;
  while (xml_child(r, depth)) {
    bool defaults = xml_is(r, STYLE, "default-style");
    if (!defaults && !xml_is(r, STYLE, "style")) {
      if (!xml_skip(r)) {
        return false;
      }
      continue;
    }
    const char *family = xml_get(r, STYLE, "family");
    const char *name = defaults ? "" : xml_get(r, STYLE, "name");
    const char *parent = xml_get(r, STYLE, "parent-style-name");
    if (!family || !name || ++doc->styles->count > 65536) {
      return false;
    }
    if (!parent) {
      parent = "";
    }
    size_t family_size = strlen(family) + 1, name_size = strlen(name) + 1;
    Style *style =
        calloc(1, sizeof *style + family_size + name_size + strlen(parent) + 1);
    if (!style) {
      return false;
    }
    memcpy(style->family, family, family_size);
    style->name = style->family + family_size;
    memcpy(style->name, name, name_size);
    style->parent = style->name + name_size;
    strcpy(style->parent, parent);
    unsigned index = bucket(family, name);
    style->next = doc->styles->buckets[index];
    doc->styles->buckets[index] = style;
    while (xml_child(r, depth + 1)) {
      if (r->space == STYLE && strlen(r->name) < 80) {
        if (!read_properties(doc->styles, style, r)) {
          return false;
        }
      } else if (!xml_skip(r)) {
        return false;
      }
    }
  }
  return !r->problem;
}

static bool style_part(OdfDocument *doc, XmlReader *r) {
  XmlEvent event;
  while ((event = xml_next(r)) != XML_END) {
    if (event == XML_FAILED) {
      return false;
    }
    if (event == XML_OPEN && r->depth == 1 && !xml_is(r, OFFICE, "document-styles")) {
      return false;
    }
    if (event == XML_OPEN && r->depth == 2) {
      if (xml_is(r, OFFICE, "styles") ? !read_styles(doc, r) : !xml_skip(r)) {
        return false;
      }
    }
  }
  return true;
}

void odf_free(OdfDocument *doc) {
  for (size_t i = 0; i < doc->count; i++) {
    free(doc->blocks[i].text);
  }
  free(doc->blocks);
  free_styles(doc->styles);
  *doc = (OdfDocument){0};
}

static bool block(OdfDocument *doc, OdfBlockKind kind, unsigned level, XmlText *text) {
  if (text->failed || doc->count >= 262144) {
    return false;
  }
  if (!doc->count || !(doc->count & (doc->count - 1))) {
    size_t capacity = doc->count ? doc->count * 2 : 1;
    OdfBlock *more = realloc(doc->blocks, capacity * sizeof *more);
    if (!more) {
      return false;
    }
    doc->blocks = more;
  }
  if (!text->text) {
    text->text = calloc(1, 1);
    if (!text->text) {
      return false;
    }
  }
  doc->blocks[doc->count++] = (OdfBlock){kind, level, text->text};
  *text = (XmlText){0};
  return true;
}

static bool manifest(XmlReader *r, const char *mime) {
  bool root = false, content = false;
  XmlEvent event;
  while ((event = xml_next(r)) != XML_END) {
    if (event == XML_FAILED) {
      return false;
    }
    if (event != XML_OPEN) {
      continue;
    }
    if (r->depth == 1 && !xml_is(r, MANIFEST, "manifest")) {
      return false;
    }
    if (r->depth == 2 && xml_is(r, MANIFEST, "file-entry")) {
      const char *path = xml_get(r, MANIFEST, "full-path");
      const char *type = xml_get(r, MANIFEST, "media-type");
      if (!path || !type) {
        return false;
      }
      if (!strcmp(path, "/")) {
        if (root || strcmp(type, mime)) {
          return false;
        }
        root = true;
      } else if (!strcmp(path, "content.xml")) {
        if (content || strcmp(type, "text/xml")) {
          return false;
        }
        content = true;
      }
    }
  }
  return root && content;
}

/* Use saved display values only. Never evaluate a document's expressions, scripts,
 * or external references to reconstruct field text. */
static bool invisible(const OdfDocument *doc, const XmlReader *r) {
  if (xml_is(r, TEXT, "span") || xml_is(r, TEXT, "p") || xml_is(r, TEXT, "h")) {
    const char *family = xml_is(r, TEXT, "span") ? "text" : "paragraph";
    const char *display = odf_style_property(
        doc, family, xml_get(r, TEXT, "style-name"), "text-properties", "text:display");
    if (display && !strcmp(display, "none")) {
      return true;
    }
  }
  if (xml_is(r, TABLE, "table")) {
    const char *display =
        odf_style_property(doc, "table", xml_get(r, TABLE, "style-name"),
                           "table-properties", "table:display");
    return !xml_true(display, true);
  }
  if (xml_is(r, TABLE, "table-row-group")) {
    return !xml_true(xml_get(r, TABLE, "display"), true);
  }
  if (xml_is(r, TABLE, "covered-table-cell")) {
    return true;
  }
  if (xml_is(r, TABLE, "table-row")) {
    const char *visibility = xml_get(r, TABLE, "visibility");
    return visibility &&
           (!strcmp(visibility, "collapse") || !strcmp(visibility, "filter"));
  }
  if (xml_is(r, TEXT, "section") || xml_is(r, TEXT, "variable-set") ||
      xml_is(r, TEXT, "user-field-get") || xml_is(r, TEXT, "database-display")) {
    const char *display = xml_get(r, TEXT, "display");
    return display && !strcmp(display, "none");
  }
  return xml_is(r, PRESENTATION, "notes") || xml_is(r, OFFICE, "annotation") ||
         xml_is(r, TEXT, "tracked-changes") || xml_is(r, TEXT, "ruby-text") ||
         xml_is(r, TEXT, "note-body") || xml_is(r, TEXT, "script") ||
         xml_is(r, TEXT, "page-variable-set") || xml_is(r, OFFICE, "binary-data") ||
         xml_is(r, OFFICE, "event-listeners");
}

static void characters(XmlText *text, bool *pending, const char *bytes, size_t length) {
  for (size_t i = 0; i < length; i++) {
    if (strchr(" \t\r\n", bytes[i])) {
      *pending = text->length != 0;
    } else {
      if (*pending) {
        xml_put(text, " ");
        *pending = false;
      }
      xml_put_bytes(text, bytes + i, 1);
    }
  }
}

/* Repeat a complete sequence of blocks. A cell may have multiple paragraphs,
 * and a repeated row may itself contain repeated cells and nested tables. */
typedef struct {
  size_t start, count;
} Repetition;

static bool repeat_blocks(OdfDocument *doc, Repetition span, size_t *remaining) {
  size_t end = doc->count;
  if (end == span.start || span.count <= 1) {
    return true;
  }
  if (span.count - 1 > (262144 - end) / (end - span.start)) {
    return false;
  }
  for (size_t repeat = 1; repeat < span.count; repeat++) {
    for (size_t i = span.start; i < end; i++) {
      OdfBlock source = doc->blocks[i];
      size_t length = strlen(source.text);
      if (length > *remaining) {
        return false;
      }
      *remaining -= length;
      XmlText copy = {0};
      xml_put_bytes(&copy, source.text, length);
      if (!block(doc, source.kind, source.level, &copy)) {
        xml_free(&copy);
        return false;
      }
    }
  }
  return true;
}

static bool content(OdfDocument *doc, OdfKind kind, XmlReader *r, XmlText *text) {
  Repetition repeats[XML_DEPTH] = {0};
  bool hide_paragraph = false;
  bool body = false, found = false, pending = false;
  int paragraph = 0, slide = 0;
  unsigned level = 0, list = 0;
  size_t remaining = ZIRAN_ZIP_BYTE_LIMIT;
  OdfBlockKind style = ODF_PARAGRAPH;
  XmlEvent event;
  while ((event = xml_next(r)) != XML_END) {
    if (event == XML_FAILED || text->failed) {
      return false;
    }
    if (event == XML_CLOSE) {
      if (paragraph && r->depth < paragraph) {
        if (hide_paragraph) {
          xml_free(text);
        } else if (!block(doc, style, level, text)) {
          return false;
        }
        paragraph = 0;
      }
      if (repeats[r->depth].count) {
        if (!repeat_blocks(doc, repeats[r->depth], &remaining)) {
          return false;
        }
        repeats[r->depth].count = 0;
      }
      if (slide && r->depth < slide) {
        slide = 0;
      }
      if (xml_is(r, TEXT, "list") && list) {
        list--;
      }
      continue;
    }
    if (event == XML_TEXT) {
      if (paragraph) {
        characters(text, &pending, r->text, r->text_length);
      }
      continue;
    }
    if (r->depth == 1) {
      if (!xml_is(r, OFFICE, "document-content")) {
        return false;
      }
    } else if (r->depth == 2) {
      if (xml_is(r, OFFICE, "automatic-styles")) {
        if (!read_styles(doc, r)) {
          return false;
        }
      } else if (!xml_is(r, OFFICE, "body")) {
        if (!xml_skip(r)) {
          return false;
        }
      } else if (body) {
        return false;
      } else {
        body = true;
      }
    } else if (r->depth == 3) {
      const char *body_name = kind == ODF_TEXT           ? "text"
                              : kind == ODF_PRESENTATION ? "presentation"
                                                         : "spreadsheet";
      if (found || !xml_is(r, OFFICE, body_name)) {
        return false;
      }
      found = true;
      if (kind == ODF_SPREADSHEET && !xml_skip(r)) {
        return false;
      }
    } else if (kind == ODF_PRESENTATION && !slide) {
      if (r->depth == 4 && xml_is(r, DRAW, "page")) {
        const char *visibility =
            odf_style_property(doc, "drawing-page", xml_get(r, DRAW, "style-name"),
                               "drawing-page-properties", "presentation:visibility");
        if (visibility && !strcmp(visibility, "hidden")) {
          if (!xml_skip(r)) {
            return false;
          }
          continue;
        }
        slide = r->depth;
        const char *name = xml_get(r, DRAW, "name");
        xml_put(text, name ? name : "");
        if (!block(doc, ODF_SLIDE, 0, text)) {
          return false;
        }
      } else if (!xml_skip(r)) {
        return false;
      }
    } else if (invisible(doc, r)) {
      if (!xml_skip(r)) {
        return false;
      }
    } else if (xml_is(r, TABLE, "table-row") || xml_is(r, TABLE, "table-cell")) {
      const char *attribute = xml_is(r, TABLE, "table-row") ? "number-rows-repeated"
                                                            : "number-columns-repeated";
      const char *value = xml_get(r, TABLE, attribute);
      int64_t count = value ? xml_integer(value, -1) : 1;
      if (count < 1 || (uint64_t)count > SIZE_MAX) {
        return false;
      }
      repeats[r->depth - 1] = (Repetition){doc->count, (size_t)count};
    } else if (paragraph && xml_is(r, TEXT, "hidden-paragraph")) {
      hide_paragraph |= xml_true(xml_get(r, TEXT, "is-hidden"), false);
    } else if (paragraph && (xml_is(r, TEXT, "hidden-text") ||
                             xml_is(r, TEXT, "conditional-text"))) {
      const char *value = NULL;
      bool hidden = false;
      if (xml_is(r, TEXT, "hidden-text")) {
        hidden = xml_true(xml_get(r, TEXT, "is-hidden"), false);
        value = xml_get(r, TEXT, "string-value");
      } else {
        const char *state = xml_get(r, TEXT, "current-value");
        if (state) {
          value = xml_get(r, TEXT,
                          xml_true(state, false) ? "string-value-if-true"
                                                 : "string-value-if-false");
        }
      }
      if (!hidden && value) {
        characters(text, &pending, value, strlen(value));
      }
      if ((hidden || value) && !xml_skip(r)) {
        return false;
      }
    } else if (xml_is(r, TEXT, "list")) {
      list++;
    } else if (!paragraph && (xml_is(r, TEXT, "p") || xml_is(r, TEXT, "h"))) {
      paragraph = r->depth;
      hide_paragraph = false;
      pending = false;
      style = xml_is(r, TEXT, "h") ? ODF_HEADING : ODF_PARAGRAPH;
      level = list;
      if (style == ODF_HEADING) {
        int64_t n = xml_integer(xml_get(r, TEXT, "outline-level"), 1);
        level = n > 0 && n <= 10 ? (unsigned)n : 1;
      }
    } else if (paragraph && (xml_is(r, TEXT, "s") || xml_is(r, TEXT, "tab") ||
                             xml_is(r, TEXT, "line-break"))) {
      if (pending) {
        xml_put(text, " ");
        pending = false;
      }
      if (xml_is(r, TEXT, "s")) {
        const char *count = xml_get(r, TEXT, "c");
        int64_t n = count ? xml_integer(count, -1) : 1;
        if (n < 1 || (uint64_t)n > remaining) {
          return false;
        }
        remaining -= (size_t)n;
        while (n-- > 0) {
          xml_put(text, " ");
        }
      } else {
        xml_put(text, xml_is(r, TEXT, "tab") ? "\t" : "\n");
      }
    }
  }
  return found;
}

typedef struct {
  const char *name;
  uint16_t start, count;
} OdfName;

#include "odf_structure.h"

/* Namespace mappings use the XML reader's resolved URI, never the spelling of
 * the prefix in the document. ID zero is reserved for a Relax NG wildcard. */
static unsigned structure_name(int space, size_t address, const char *local) {
  const char *prefix;
  if (space == XML_UNKNOWN && address == SIZE_MAX) {
    prefix = "xml";
  } else if (space > 0) {
    prefix = odf_namespaces[space - 1].prefix;
  } else {
    return 0;
  }
  size_t length = strlen(prefix);
  size_t lo = 1, hi = sizeof odf_names / sizeof *odf_names;
  while (lo < hi) {
    size_t mid = (lo + hi) / 2;
    const char *key = odf_names[mid].name;
    int cmp = strncmp(key, prefix, length);
    if (!cmp) {
      cmp = key[length] == ':' ? strcmp(key + length + 1, local) : key[length] - ':';
    }
    if (cmp == 0) {
      return (unsigned)mid;
    }
    if (cmp < 0) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }
  return 0;
}

static bool accepts(unsigned parent, unsigned member, bool attribute) {
  const OdfName *name = &odf_names[parent];
  const uint16_t *items = odf_members + name->start;
  unsigned lo = 0, hi = name->count, target = 2 * member + attribute;
  while (lo < hi) {
    unsigned mid = (lo + hi) / 2;
    if (items[mid] < target) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }
  return lo < name->count && items[lo] == target;
}

static bool placement(XmlReader *r, OdfPlacement *issue) {
  unsigned stack[XML_DEPTH];
  XmlEvent event;
  while ((event = xml_next(r)) != XML_END) {
    if (event == XML_FAILED) {
      return false;
    }
    if (event != XML_OPEN) {
      continue;
    }
    unsigned owner = structure_name(r->space, r->element_address, r->name);
    if (r->depth > 1) {
      unsigned parent = stack[r->depth - 2];
      if (accepts(parent, 0, false)) {
        if (!xml_skip(r)) {
          return false;
        }
        continue;
      }
      if (!owner || !accepts(parent, owner, false)) {
        *issue = (OdfPlacement){odf_names[parent].name,
                                owner ? odf_names[owner].name : NULL, false};
        return false;
      }
    } else if (!owner) {
      return false;
    }
    stack[r->depth - 1] = owner;
    if (!accepts(owner, 0, true)) {
      for (int i = 0; i < r->attribute_count; i++) {
        const XmlAttribute *a = &r->attributes[i];
        unsigned key = structure_name(a->space, a->address, r->store.text + a->name);
        if (!key || !accepts(owner, key, true)) {
          *issue = (OdfPlacement){odf_names[owner].name,
                                  key ? odf_names[key].name : NULL, true};
          return false;
        }
      }
    }
  }
  return true;
}

static bool read_package(OdfDocument *out, OdfKind kind, const unsigned char *bytes,
                         size_t length, OdfPlacement *issue) {
  if (!out || !bytes ||
      (kind != ODF_TEXT && kind != ODF_PRESENTATION &&
       !(issue && kind == ODF_SPREADSHEET))) {
    return false;
  }
  *out = (OdfDocument){0};
  const char *mime = kind == ODF_TEXT           ? MIME "text"
                     : kind == ODF_PRESENTATION ? MIME "presentation"
                                                : MIME "spreadsheet";
  ZiranZipArchive zip = {0};
  bool ok = false;
  XmlText text = {0};
  XmlReader *reader = calloc(1, sizeof *reader);
  if (reader && ziran_zip_parse(&zip, bytes, length)) {
    const char *parts[] = {"mimetype", "META-INF/manifest.xml", "styles.xml",
                           "content.xml"};
    for (size_t part = 0; part < 4; part++) {
      size_t i = 0;
      while (i < zip.count && strcmp(zip.entries[i].name, parts[part])) {
        i++;
      }
      if (part == 2 && i == zip.count) {
        continue;
      }
      unsigned char *data = i < zip.count ? ziran_zip_read(&zip, i) : NULL;
      if (!data) {
        break;
      }
      size_t size = zip.entries[i].size;
      bool valid;
      if (part == 0) {
        valid = size == strlen(mime) && !memcmp(data, mime, size);
      } else {
        if (issue && part >= 2) {
          xml_start(reader, data, size, odf_namespaces);
          valid = placement(reader, issue);
          xml_finish(reader);
          if (!valid) {
            free(data);
            break;
          }
        }
        xml_start(reader, data, size, spaces);
        valid = part == 1   ? manifest(reader, mime)
                : part == 2 ? style_part(out, reader)
                            : content(out, kind, reader, &text);
        xml_finish(reader);
      }
      free(data);
      if (!valid) {
        break;
      }
      ok = part == 3;
    }
  }
  free(reader);
  xml_free(&text);
  ziran_zip_clear(&zip);
  if (!ok) {
    odf_free(out);
  }
  return ok;
}

bool odf_read(OdfDocument *out, OdfKind kind, const unsigned char *bytes,
              size_t length) {
  return read_package(out, kind, bytes, length, NULL);
}

bool odf_read_checked(OdfDocument *out, OdfKind kind, const unsigned char *bytes,
                      size_t length, OdfPlacement *issue) {
  OdfPlacement local = {0};
  if (issue) {
    *issue = local;
  }
  return read_package(out, kind, bytes, length, issue ? issue : &local);
}
