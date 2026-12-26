#include "odf.h"
#include "../../modules/spreadsheet/xml.h"
#include "../../modules/zip/archive.h"

#include <stdlib.h>
#include <string.h>

#define NS "urn:oasis:names:tc:opendocument:xmlns:"
#define MIME "application/vnd.oasis.opendocument."

enum { OFFICE = 1, TEXT, DRAW, PRESENTATION, MANIFEST, TABLE };

static const XmlSpace spaces[] = {{NS "office:1.0", "office", OFFICE},
                                  {NS "text:1.0", "text", TEXT},
                                  {NS "drawing:1.0", "draw", DRAW},
                                  {NS "presentation:1.0", "presentation", PRESENTATION},
                                  {NS "table:1.0", "table", TABLE},
                                  {NS "manifest:1.0", "manifest", MANIFEST},
                                  {NULL, NULL, 0}};

void odf_free(OdfDocument *doc) {
  for (size_t i = 0; i < doc->count; i++) {
    free(doc->blocks[i].text);
  }
  free(doc->blocks);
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
static bool invisible(const XmlReader *r) {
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
      if (!xml_is(r, OFFICE, "body")) {
        if (!xml_skip(r)) {
          return false;
        }
      } else if (body) {
        return false;
      } else {
        body = true;
      }
    } else if (r->depth == 3) {
      if (found || !xml_is(r, OFFICE, kind == ODF_TEXT ? "text" : "presentation")) {
        return false;
      }
      found = true;
    } else if (kind == ODF_PRESENTATION && !slide) {
      if (r->depth == 4 && xml_is(r, DRAW, "page")) {
        slide = r->depth;
        const char *name = xml_get(r, DRAW, "name");
        xml_put(text, name ? name : "");
        if (!block(doc, ODF_SLIDE, 0, text)) {
          return false;
        }
      } else if (!xml_skip(r)) {
        return false;
      }
    } else if (invisible(r)) {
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

bool odf_read(OdfDocument *out, OdfKind kind, const unsigned char *bytes,
              size_t length) {
  if (!out || !bytes || (kind != ODF_TEXT && kind != ODF_PRESENTATION)) {
    return false;
  }
  *out = (OdfDocument){0};
  const char *mime = kind == ODF_TEXT ? MIME "text" : MIME "presentation";
  ZiranZipArchive zip = {0};
  bool ok = false;
  XmlText text = {0};
  XmlReader *reader = calloc(1, sizeof *reader);
  if (reader && ziran_zip_parse(&zip, bytes, length)) {
    const char *parts[] = {"mimetype", "META-INF/manifest.xml", "content.xml"};
    for (size_t part = 0; part < 3; part++) {
      size_t i = 0;
      while (i < zip.count && strcmp(zip.entries[i].name, parts[part])) {
        i++;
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
        xml_start(reader, data, size, spaces);
        valid = part == 1 ? manifest(reader, mime) : content(out, kind, reader, &text);
        xml_finish(reader);
      }
      free(data);
      if (!valid) {
        break;
      }
      ok = part == 2;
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
