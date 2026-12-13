/* HTML documents enter the same checked element tree and resource pipeline as
 * JSX. The parser, including its error recovery, owns HTML syntax and entities.
 * No generated source text, browser or HTML parser is needed at launch. */
#include "frontend.h"
#include "../ui/html/document.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

typedef struct {
  Source *source;
  Node **imports;
  Node *window;
  size_t images;
  const char *base;
} HtmlPage;

int frontend_html_document(const char *path) {
  const char *suffix = path ? strrchr(path, '.') : NULL;
  return suffix && (!strcmp(suffix, ".html") || !strcmp(suffix, ".htm"));
}

/* HTML handlers have already been identified by the document parser. The
 * remaining attributes are data, even when their names start with "on". */
int frontend_jsx_event(const Node *attribute) {
  return !strncmp(attribute->text, "on", 2) &&
         !frontend_html_document(attribute->source->path);
}

/* Resolve metadata before walking the page. The first base applies even to
 * relative links preceding it in the document. */
const char *frontend_html_head_url(const HtmlNode *root, const char *tag,
                                   const char *rel) {
  for (const HtmlNode *n = root->first_child; n; n = n->next_sibling) {
    if (n->type != HTML_ELEMENT) {
      continue;
    }
    if (!strcmp(n->name, "html") || !strcmp(n->name, "head")) {
      const char *value = frontend_html_head_url(n, tag, rel);
      if (value) {
        return value;
      }
    } else if (!strcmp(n->name, tag)) {
      const char *kind = html_element_attribute(n, "rel");
      const char *url = html_element_attribute(n, "href");
      if (url && (!rel || (kind && !strcasecmp(kind, rel)))) {
        return url;
      }
    }
  }
  return NULL;
}

static Node *literal(Source *s, const char *text, size_t length) {
  Node *value = source_node(s, N_STRING, 0);
  value->text = source_text(s->arena, text, length);
  value->text_length = length;
  return value;
}

static Node *attribute(Source *s, const char *name, Node *value) {
  Node *property = source_node(s, N_PROPERTY, 0);
  property->text = source_text(s->arena, name, strlen(name));
  property->a = value;
  return property;
}

static Node *resource(HtmlPage *page, const char *url) {
  Source *s = page->source;
  Node *import = source_node(s, N_IMPORT, 0);
  *page->imports = import;
  page->imports = &import->next;
  if (url) {
    // A leading slash is relative to the HTML entry's document root.
    if (*url == '/') {
      url++;
    }
    char *path = source_alloc(s->arena, strlen(url) + 3);
    strcpy(path, "./");
    strcat(path, url);
    import->text = path;
  }
  return import;
}

/* Keep linked sheets as URLs into the packaged site. This preserves the base
 * for relative imports and font URLs without embedding each stylesheet twice. */
static void linked_sheet(HtmlPage *page, const char *path) {
  Source *s = page->source;
  char *body = source_alloc(s->arena, 2 * strlen(path) + 16);
  strcpy(body, "@import \"");
  char *out = body + strlen(body);
  for (; *path; path++) {
    if (*path == '"' || *path == '\\') {
      *out++ = '\\';
    }
    if (*path == '\n' || *path == '\r' || *path == '\f') {
      source_error(s, 0, "invalid stylesheet URL");
    }
    *out++ = *path;
  }
  strcpy(out, "\";");
  resource(page, NULL)->b = literal(s, body, out - body + 2);
}

static Node *image_source(HtmlPage *page, const char *url) {
  Source *s = page->source;
  const char *path = frontend_html_path(s->arena, url, page->base);
  const char *ext = path ? strrchr(path, '.') : NULL;
  if (!ext || (strcmp(ext, ".png") && strcmp(ext, ".webp") && strcmp(ext, ".avif"))) {
    const char *src = path ? path : url;
    return literal(s, src, strlen(src));
  }
  Node *import = resource(page, path);
  char name[48];
  snprintf(name, sizeof name, "image%zu", ++page->images);
  Node *binding = import->items = source_node(s, N_BIND, 0);
  binding->text = "default";
  binding->a = source_node(s, N_NAME, 0);
  binding->a->text = source_text(s->arena, name, strlen(name));
  Node *ref = source_node(s, N_NAME, 0);
  ref->text = binding->a->text;
  return ref;
}

static Node *text_content(Source *s, const HtmlNode *parent) {
  size_t size = 0;
  for (const HtmlNode *c = parent->first_child; c; c = c->next_sibling) {
    if (c->type == HTML_TEXT) {
      size += c->data_length;
    }
  }
  char *text = source_alloc(s->arena, size + 1);
  size_t at = 0;
  for (const HtmlNode *c = parent->first_child; c; c = c->next_sibling) {
    if (c->type == HTML_TEXT) {
      memcpy(text + at, c->data, c->data_length);
      at += c->data_length;
    }
  }
  Node *value = source_node(s, N_STRING, 0);
  value->text = text;
  value->text_length = size;
  return value;
}

static int boolean_attribute(const char *name) {
  static const char *const names[] = {"disabled", "checked",    "readonly", "required",
                                      "selected", "multiple",   "open",     "autofocus",
                                      "hidden",   "novalidate", "inert"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    if (!strcmp(name, names[i])) {
      return 1;
    }
  }
  return 0;
}

static Node *page_children(HtmlPage *page, const HtmlNode *parent, unsigned depth) {
  Source *s = page->source;
  if (depth > 256) {
    source_error(s, 0, "HTML element nesting is too deep");
  }
  Node *children = NULL, **tail = &children;
  for (const HtmlNode *child = parent->first_child; child;
       child = child->next_sibling) {
    if (child->type == HTML_TEXT) {
      if (parent->type == HTML_DOCUMENT || !strcmp(parent->name, "head") ||
          !strcmp(parent->name, "html")) {
        continue;
      }
      *tail = literal(s, child->data, child->data_length);
      tail = &(*tail)->next;
      continue;
    }
    if (child->type != HTML_ELEMENT) {
      continue;
    }
    const char *tag = child->name;
    // Scripts and browsing contexts belong to the browser document, never
    // to the native layout tree. frontend_website links the page scripts.
    if (!strcmp(tag, "script") || !strcmp(tag, "iframe") || !strcmp(tag, "base") ||
        !strcmp(tag, "frameset")) {
      continue;
    }
    if (!strcmp(tag, "title") && child->ns == HTML_NS_HTML) {
      if (!page->window->items) {
        page->window->items = attribute(s, "title", text_content(s, child));
      }
      continue;
    }
    if (!strcmp(tag, "style") || !strcmp(tag, "link")) {
      const char *media = html_element_attribute(child, "media");
      const char *type = html_element_attribute(child, "type");
      if (!strcmp(tag, "link")) {
        const char *rel = html_element_attribute(child, "rel");
        if (!rel || strcasecmp(rel, "stylesheet")) {
          continue;
        }
      }
      if ((media && *media && strcasecmp(media, "all")) ||
          (type && *type && strcasecmp(type, "text/css"))) {
        continue;
      }
      if (!strcmp(tag, "style")) {
        resource(page, NULL)->b = text_content(s, child);
      } else {
        const char *url = frontend_html_path(
            s->arena, html_element_attribute(child, "href"), page->base);
        const char *ext = url ? strrchr(url, '.') : NULL;
        if (ext && !strcmp(ext, ".css")) {
          linked_sheet(page, url);
        }
      }
      continue;
    }
    if (!strcmp(tag, "head")) {
      page_children(page, child, depth + 1);
      continue;
    }
    if (!strcmp(tag, "meta") || !strcmp(tag, "template")) {
      continue;
    }
    Node *element = source_node(s, N_JSX, 0);
    element->text = source_text(s->arena, tag, strlen(tag));
    Node **props = &element->items;
    for (const HtmlAttribute *a = child->attributes; a; a = a->next) {
      const char *name = a->name;
      if (html_event_handler(child, a).target != HTML_NO_HANDLER) {
        continue;
      }
      Node *value;
      if (!strcmp(tag, "img") && !strcmp(name, "src")) {
        value = image_source(page, a->value);
      } else if (boolean_attribute(name)) {
        value = source_node(s, N_BOOL, 0);
        value->number = 1;
      } else {
        value = literal(s, a->value, strlen(a->value));
      }
      if (!strcmp(name, "class")) {
        name = "className";
      } else if (!strcmp(tag, "input") && !strcmp(name, "checked")) {
        name = "defaultChecked";
      } else if (!strcmp(tag, "input") && !strcmp(name, "value") &&
                 html_element_attribute(child, "type") &&
                 !strcasecmp(html_element_attribute(child, "type"), "range")) {
        name = "defaultValue";
      }
      *props = attribute(s, name, value);
      props = &(*props)->next;
    }
    if (!strcmp(tag, "textarea")) {
      *props = attribute(s, "value", text_content(s, child));
    } else {
      element->a = page_children(page, child, depth + 1);
    }
    *tail = element;
    tail = &element->next;
  }
  return children;
}

Node *frontend_html(Source *s) {
  HtmlDocument *doc = html_document_parse(s->text, s->length);
  if (!doc) {
    source_error(s, 0, "cannot allocate HTML document");
  }
  Node *tree = source_node(s, N_BLOCK, 0);
  Node *entry = source_node(s, N_EXPORT, 0);
  entry->flags = F_EXPORT | F_DEFAULT;
  entry->a = source_node(s, N_JSX, 0);
  entry->a->text = "window";
  const char *base = frontend_html_head_url(html_document_root(doc), "base", NULL);
  HtmlPage page = {s, &tree->items, entry->a, 0, base};
  entry->a->a = page_children(&page, html_document_root(doc), 0);
  *page.imports = entry;
  html_document_free(doc);
  return tree;
}
