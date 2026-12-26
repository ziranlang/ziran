#include "ooxml.h"

/* Share the spreadsheet XML reader and ZIP limits. Only OPC navigation and
   the two document vocabularies belong here. */
#include "../../modules/spreadsheet/xml.h"
#include "../../modules/zip/archive.h"

#include <stdlib.h>
#include <string.h>

#define TRANS "http://schemas.openxmlformats.org/"
#define STRICT "http://purl.oclc.org/ooxml/"
#define OFFICE TRANS "officeDocument/2006/relationships"
#define STRICT_OFFICE STRICT "officeDocument/relationships"

enum { PACKAGE = 1, REL, WORD, PRESENTATION, DRAWING };

static const XmlSpace spaces[] = {{TRANS "package/2006/relationships", "rel", PACKAGE},
                                  {STRICT "package/relationships", "rel", PACKAGE},
                                  {OFFICE, "r", REL},
                                  {STRICT_OFFICE, "r", REL},
                                  {TRANS "wordprocessingml/2006/main", "w", WORD},
                                  {STRICT "wordprocessingml/main", "w", WORD},
                                  {TRANS "presentationml/2006/main", "p", PRESENTATION},
                                  {STRICT "presentationml/main", "p", PRESENTATION},
                                  {TRANS "drawingml/2006/main", "a", DRAWING},
                                  {STRICT "drawingml/main", "a", DRAWING},
                                  {NULL, NULL, 0}};

typedef const ZiranZipEntry *Part;

static Part find_part(const ZiranZipArchive *zip, const char *name) {
  for (size_t i = 0; i < zip->count; i++) {
    if (!zip->entries[i].directory && !strcmp(zip->entries[i].name, name)) {
      return &zip->entries[i];
    }
  }
  return NULL;
}

/* Resolve against the source part, never against the .rels file. */
static Part resolve(const ZiranZipArchive *zip, const char *source,
                    const char *target) {
  char path[4097];
  const char *slash = strrchr(source, '/');
  size_t n = slash ? (size_t)(slash - source) + 1 : 0;
  if (*target == '/') {
    target++;
    n = 0;
  }
  memcpy(path, source, n);
  if (strpbrk(target, "?#:\\")) {
    return NULL;
  }
  while ((slash = strchr(target, '/'))) {
    size_t len = (size_t)(slash - target);
    if (!len) {
      return NULL;
    }
    if (len == 2 && !memcmp(target, "..", 2)) {
      if (!n) {
        return NULL;
      }
      do {
        n--;
      } while (n && path[n - 1] != '/');
    } else if (len != 1 || *target != '.') {
      if (len + 1 >= sizeof path - n) {
        return NULL;
      }
      memcpy(path + n, target, len + 1);
      n += len + 1;
    }
    target = slash + 1;
  }
  if (!*target || strlen(target) >= sizeof path - n) {
    return NULL;
  }
  strcpy(path + n, target);
  return find_part(zip, path);
}

typedef struct {
  XmlReader xml;
  unsigned char *data;
} Document;

static void close_document(Document *doc) {
  if (doc) {
    xml_finish(&doc->xml);
    free(doc->data);
    free(doc);
  }
}

static Document *open_document(ZiranZipArchive *zip, Part part, int space,
                               const char *root) {
  if (!part) {
    return NULL;
  }
  Document *doc = calloc(1, sizeof *doc);
  if (!doc) {
    return NULL;
  }
  doc->data = ziran_zip_read(zip, part - zip->entries);
  if (!doc->data) {
    free(doc);
    return NULL;
  }
  xml_start(&doc->xml, doc->data, part->size, spaces);
  if (xml_next(&doc->xml) != XML_OPEN || !xml_is(&doc->xml, space, root)) {
    close_document(doc);
    return NULL;
  }
  return doc;
}

typedef struct {
  char *id;
  Part part;
} Link;

typedef struct {
  Link links[ZIRAN_ZIP_ENTRY_LIMIT];
  size_t count;
} Links;

static Link *lookup(Links *links, const char *id) {
  for (size_t i = 0; i < links->count; i++) {
    if (!strcmp(links->links[i].id, id)) {
      return &links->links[i];
    }
  }
  return NULL;
}

static bool relationships(ZiranZipArchive *zip, Part source, Links *links,
                          Part *main_part) {
  const char *name = source ? source->name : "";
  const char *slash = strrchr(name, '/');
  const char *base = slash ? slash + 1 : name;
  XmlText path = {0};
  xml_put_bytes(&path, name, base - name);
  xml_put(&path, "_rels/");
  xml_put(&path, base);
  xml_put(&path, ".rels");
  Part rels = path.failed ? NULL : find_part(zip, path.text);
  xml_free(&path);
  Document *doc = open_document(zip, rels, PACKAGE, "Relationships");
  if (!doc) {
    return false;
  }
  XmlReader *x = &doc->xml;
  bool ok = false;
  while (xml_child(x, 1)) {
    const char *id = xml_get(x, XML_NONE, "Id");
    const char *type = xml_get(x, XML_NONE, "Type");
    const char *target = xml_get(x, XML_NONE, "Target");
    const char *mode = xml_get(x, XML_NONE, "TargetMode");
    if (!xml_is(x, PACKAGE, "Relationship") || !id || !*id || !type || !*type ||
        !target || !*target || links->count == ZIRAN_ZIP_ENTRY_LIMIT ||
        lookup(links, id)) {
      goto done;
    }
    Link *link = &links->links[links->count++];
    link->id = malloc(strlen(id) + 1);
    if (!link->id) {
      goto done;
    }
    strcpy(link->id, id);
    const char *kind = source ? OFFICE "/slide" : OFFICE "/officeDocument";
    const char *strict =
        source ? STRICT_OFFICE "/slide" : STRICT_OFFICE "/officeDocument";
    if (!strcmp(type, kind) || !strcmp(type, strict)) {
      if ((mode && strcmp(mode, "Internal")) ||
          !(link->part = resolve(zip, name, target))) {
        goto done;
      }
      if (!source) {
        if (*main_part) {
          goto done;
        }
        *main_part = link->part;
      }
    }
    if (xml_child(x, 2) || x->problem) {
      goto done;
    }
  }
  ok = !x->problem && xml_next(x) == XML_END && (source || *main_part);
done:
  close_document(doc);
  return ok;
}

/* Only direct formatting applies here. A field or a style can contain its own
   property trees, which must not affect the enclosing paragraph or run. */
static bool properties(XmlReader *x, bool bullet, XmlText *out) {
  int depth = x->depth;
  bool hidden = false;
  while (xml_child(x, depth)) {
    if (bullet && xml_is(x, DRAWING, "buChar")) {
      const char *marker = xml_get(x, XML_NONE, "char");
      if (marker && *marker) {
        xml_put(out, marker);
        xml_put(out, " ");
      }
    } else if (!bullet && xml_is(x, WORD, "vanish")) {
      hidden = xml_true(xml_get(x, WORD, "val"), true);
    }
    if (!xml_skip(x)) {
      return false;
    }
  }
  /* After rPr closes, the reader is at the enclosing run's depth. */
  return !x->problem && (!hidden || xml_skip(x));
}

static bool extract(ZiranZipArchive *zip, Part part, bool slide, XmlText *out) {
  Document *doc =
      open_document(zip, part, slide ? PRESENTATION : WORD, slide ? "sld" : "document");
  if (!doc) {
    return false;
  }
  XmlReader *x = &doc->xml;
  int ns = slide ? DRAWING : WORD;
  bool body = slide, seen = false;
  /* A Word text box can contain paragraphs inside a drawing in a run. */
  int paragraphs[XML_DEPTH], count = 0, text = 0;
  bool runs[XML_DEPTH + 1] = {false};
  XmlEvent event;
  while ((event = xml_next(x)) != XML_END && event != XML_FAILED && !out->failed) {
    if (event == XML_OPEN) {
      runs[x->depth] = xml_is(x, WORD, "r");
    }
    if (event == XML_CLOSE) {
      if (x->depth < text) {
        text = 0;
      }
      if (count && x->depth < paragraphs[count - 1]) {
        count--;
      }
    } else if (event == XML_TEXT) {
      if (text) {
        xml_put_bytes(out, x->text, x->text_length);
      }
    } else if (text) {
      break;
    } else if (!slide && x->depth == 2) {
      if (xml_is(x, WORD, "body")) {
        if (body) {
          break;
        }
        body = true;
      } else if (!xml_skip(x)) {
        break;
      }
    } else if (count && ((slide && x->depth == paragraphs[count - 1] + 1 &&
                          xml_is(x, DRAWING, "pPr")) ||
                         (!slide && runs[x->depth - 1] && xml_is(x, WORD, "rPr")))) {
      if (!properties(x, slide, out)) {
        break;
      }
    } else if (xml_is(x, WORD, "del") || xml_is(x, WORD, "moveFrom") ||
               xml_is(x, ns, "pPr") || xml_is(x, ns, "rPr")) {
      if (!xml_skip(x)) {
        break;
      }
    } else if (xml_is(x, ns, "p")) {
      if (seen) {
        xml_put(out, "\n");
      }
      seen = true;
      paragraphs[count++] = x->depth;
    } else if (count && xml_is(x, ns, "t")) {
      text = x->depth;
    } else if (count && !slide && xml_is(x, WORD, "noBreakHyphen")) {
      xml_put(out, "\xe2\x80\x91");
    } else if (count && !slide && xml_is(x, WORD, "softHyphen")) {
      xml_put(out, "\xc2\xad");
    } else if (count && !slide && (xml_is(x, WORD, "tab") || xml_is(x, WORD, "ptab"))) {
      xml_put(out, "\t");
    } else if (count && (xml_is(x, ns, "br") || (!slide && xml_is(x, WORD, "cr")))) {
      xml_put(out, "\n");
    }
  }
  close_document(doc);
  return event == XML_END && body && !out->failed;
}

static bool presentation(ZiranZipArchive *zip, Part main_part, Links *links,
                         XmlText *out) {
  Document *doc = open_document(zip, main_part, PRESENTATION, "presentation");
  if (!doc) {
    return false;
  }
  XmlReader *x = &doc->xml;
  bool list = false, seen = false, ok = false;
  bool used[ZIRAN_ZIP_ENTRY_LIMIT] = {false};
  while (xml_child(x, 1)) {
    if (!xml_is(x, PRESENTATION, "sldIdLst")) {
      if (!xml_skip(x)) {
        goto done;
      }
      continue;
    }
    if (list) {
      goto done;
    }
    list = true;
    while (xml_child(x, 2)) {
      const char *id = xml_get(x, REL, "id");
      int64_t number = xml_integer(xml_get(x, XML_NONE, "id"), -1);
      if (number < 256 || number > 2147483647) {
        goto done;
      }
      Link *link = id ? lookup(links, id) : NULL;
      if (!xml_is(x, PRESENTATION, "sldId") || !link || !link->part ||
          used[link->part - zip->entries]) {
        goto done;
      }
      used[link->part - zip->entries] = true;
      if (seen) {
        xml_put(out, "\f");
      }
      seen = true;
      if (!extract(zip, link->part, true, out) || !xml_skip(x)) {
        goto done;
      }
    }
    if (x->problem) {
      goto done;
    }
  }
  ok = list && !x->problem && xml_next(x) == XML_END;
done:
  close_document(doc);
  return ok;
}

static void clear_links(Links *links) {
  while (links->count) {
    free(links->links[--links->count].id);
    links->links[links->count].part = NULL;
  }
}

int ziran_ooxml_text(const unsigned char *bytes, size_t length, int pptx, char **out) {
  if (!out) {
    return 0;
  }
  *out = NULL;
  ZiranZipArchive zip = {0};
  XmlText result = {0};
  Part main_part = NULL;
  Links links = {0};
  bool ok = bytes && ziran_zip_parse(&zip, bytes, length) &&
            relationships(&zip, NULL, &links, &main_part);
  clear_links(&links);
  if (ok) {
    xml_put(&result, "");
    if (pptx) {
      ok = relationships(&zip, main_part, &links, NULL) &&
           presentation(&zip, main_part, &links, &result);
      clear_links(&links);
    } else {
      ok = extract(&zip, main_part, false, &result);
    }
  }
  ziran_zip_clear(&zip);
  if (!ok || result.failed) {
    xml_free(&result);
    return 0;
  }
  *out = result.text;
  return 1;
}
