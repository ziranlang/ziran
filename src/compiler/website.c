/* Discover local documents, media and scripts before linking. JavaScript
 * enters the regular module graph. The site index connects public URLs to
 * resources and parser-ordered script tags to executable ZX entry points. */
#define _GNU_SOURCE
#include "frontend.h"
#include "../platform/files.h"
#include "../ui/html/document.h"
#include "../zx/json.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct File File;

struct File {
  const char *path, *route, *base;
  unsigned char *bytes;
  size_t length;
  HtmlNode *head;
  int manifest, scripted, changed;
  File *next;
};

typedef struct DataAttribute {
  const char *name, *value;
  struct DataAttribute *next;
} DataAttribute;

typedef struct ImportPattern {
  const char *directory, *prefix, *suffix;
  struct ImportPattern *next;
  const char *attribute;
  File from;
} ImportPattern;

typedef struct Website {
  Frontend *frontend;
  Arena document_arena;
  unsigned inline_count;
  const char *origin;
  File *files, **tail, *document;
  ImportPattern *patterns;
  DataAttribute *attributes;
} Site;

/* Canonical volume roots already include their trailing separator. */
static size_t root_prefix(Frontend *f) {
  size_t n = strlen(f->entry_dir);
  return n && f->entry_dir[n - 1] == '/' ? n - 1 : n;
}

static int extension(const char *path, const char *suffix) {
  const char *dot = strrchr(path, '.');
  return dot && !strcasecmp(dot, suffix);
}

static const char *mime_type(const char *path) {
  static const char *const types[][2] = {
      {".html", "text/html"},        {".htm", "text/html"},
      {".css", "text/css"},          {".js", "text/javascript"},
      {".mjs", "text/javascript"},   {".svg", "image/svg+xml"},
      {".png", "image/png"},         {".webp", "image/webp"},
      {".avif", "image/avif"},       {".jpg", "image/jpeg"},
      {".jpeg", "image/jpeg"},       {".gif", "image/gif"},
      {".ico", "image/x-icon"},      {".woff2", "font/woff2"},
      {".woff", "font/woff"},        {".ttf", "font/ttf"},
      {".json", "application/json"}, {".webmanifest", "application/manifest+json"},
      {".xml", "application/xml"},   {".mp4", "video/mp4"},
      {".webm", "video/webm"},       {".mp3", "audio/mpeg"},
      {".wasm", "application/wasm"}, {".txt", "text/plain"}};
  for (size_t i = 0; i < sizeof types / sizeof *types; i++) {
    if (extension(path, types[i][0])) {
      return types[i][1];
    }
  }
  return "application/octet-stream";
}

/* URL decoding is for lookup only. Preserve queries and fragments in the
 * published documents so caching and same-document links keep working. */
char *frontend_html_path(Arena *arena, const char *url, const char *base) {
  if (!url || !*url || *url == '#' || *url == '?' || !strncmp(url, "//", 2) ||
      url[strcspn(url, "/:?#")] == ':') {
    return NULL;
  }
  size_t prefix = 0;
  if (base) {
    if (!strncmp(base, "//", 2) || base[strcspn(base, "/:?#")] == ':') {
      return NULL;
    }
    if (*url != '/') {
      prefix = strcspn(base, "?#");
      while (prefix && base[prefix - 1] != '/') {
        prefix--;
      }
    }
  }
  size_t length = strcspn(url, "?#");
  char *path = source_alloc(arena, prefix + length + 1);
  if (prefix) {
    memcpy(path, base, prefix);
  }
  memcpy(path + prefix, url, length);
  char *out = path;
  for (char *p = path; *p; p++) {
    if (*p == '%' && isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2])) {
      char digits[] = {p[1], p[2], 0};
      unsigned char byte = strtol(digits, NULL, 16);
      if (!byte || byte == '/' || byte == '\\') {
        zx_error("invalid encoded website path: %s", url);
      }
      *out++ = byte;
      p += 2;
    } else {
      *out++ = *p;
    }
  }
  *out = 0;
  return path;
}

static File *include_url(Site *site, const File *from, const char *url, int required) {
  Frontend *f = site->frontend;
  if (!url) {
    return NULL;
  }
  const char *base = from ? from->base : NULL;
  if (site->origin && !strncasecmp(url, site->origin, strlen(site->origin)) &&
      url[strlen(site->origin)] == '/') {
    url += strlen(site->origin);
    base = NULL;
  }
  const char *path = frontend_html_path(&f->arena, url, base);
  if (!path) {
    return NULL;
  }
  const char *slash = from && *path != '/' ? strrchr(from->route, '/') : NULL;
  size_t prefix = slash ? (size_t)(slash - from->route + 1) : 0;
  size_t root = root_prefix(f);
  char *file = source_alloc(&f->arena, root + prefix + strlen(path) + 16);
  sprintf(file, "%.*s/%.*s%s", (int)root, f->entry_dir, (int)prefix,
          from ? from->route : "", *path == '/' ? path + 1 : path);
  HostFileInfo st;
  if (!host_stat(file, 1, &st) && st.kind == HOST_DIRECTORY) {
    strcat(file, "/index.html");
  }
  char *real = host_realpath(file);
  if (!real || host_stat(real, 1, &st) || st.kind != HOST_FILE) {
    free(real);
    if (required) {
      zx_error("%s: missing website resource %s", from ? from->path : file, url);
    }
    return NULL;
  }
  if (strncmp(real, f->entry_dir, root) || real[root] != '/') {
    zx_error("website reference leaves the document root: %s", url);
  }
  for (File *it = site->files; it; it = it->next) {
    if (!strcmp(it->path, real)) {
      free(real);
      return it;
    }
  }
  File *item = source_alloc(&f->arena, sizeof *item);
  item->path = source_text(&f->arena, real, strlen(real));
  item->route = item->path + root + 1;
  free(real);
  *site->tail = item;
  site->tail = &item->next;
  return item;
}

static const char *space(const char *p) {
  while (isspace((unsigned char)*p)) {
    p++;
  }
  return p;
}

static const char *quoted_end(const char *p) {
  char quote = *p++;
  while (*p && *p != quote) {
    p += *p == '\\' && p[1] ? 2 : 1;
  }
  return p;
}

/* Walk CSS strings and comments separately. A URL inside a comment, content
 * string or inline data value must not cause a filesystem access. */
static void stylesheet(Site *site, File *file, const char *text) {
  for (const char *p = text; *p;) {
    if (!strncmp(p, "/*", 2)) {
      p = strstr(p + 2, "*/");
      if (!p) {
        return;
      }
      p += 2;
      continue;
    }
    if (*p == '\'' || *p == '"') {
      p = quoted_end(p);
      p += !!*p;
      continue;
    }
    int import = !strncasecmp(p, "@import", 7);
    if (import) {
      p = space(p + 7);
    }
    int function = !strncasecmp(p, "url(", 4);
    if (function) {
      p = space(p + 4);
    } else if (!import || (*p != '\'' && *p != '"')) {
      p += !!*p;
      continue;
    }
    int quoted = *p == '\'' || *p == '"';
    const char *start = p + quoted;
    p = quoted ? quoted_end(p) : p + strcspn(p, ") \t\r\n");
    include_url(site, file, source_text(&site->frontend->arena, start, p - start), 1);
    if (quoted && *p) {
      p++;
    }
  }
}

/* Imported scripts and HTML script entries share the compiler's module
 * registry. Only the public document and media graph becomes resources. */
static File *script_file(Site *site, const File *from, const char *url) {
  File *script = include_url(site, from, url, 1);
  if (!script || strcmp(mime_type(script->path), "text/javascript")) {
    zx_error("%s: expected a local .js or .mjs script: %s", from->path, url);
  }
  return script;
}

static File script_base(Frontend *f, SourceModule *m) {
  if (m->inline_script) {
    return *f->website->document;
  }
  return (File){.path = m->path, .route = m->path + root_prefix(f) + 1};
}

const char *frontend_script_path(Frontend *f, SourceModule *m, Node *import) {
  File from = script_base(f, m);
  return script_file(f->website, &from, import->text)->path;
}

// A computed specifier is evaluated by ZX at the call site. Limit discovery
// to the part of the site's module tree allowed by its known URL segments.
static void import_pattern(Frontend *f, SourceModule *m, Scope *scope, Node *arg,
                           unsigned depth) {
  Site *site = f->website;
  if (arg->kind == N_NAME && depth < 16) {
    Symbol *s = frontend_find(scope, arg->text, 0);
    Node *decl = s ? s->declaration : NULL;
    if (decl && decl->kind == N_BIND && (decl->flags & F_CONST) && decl->b &&
        decl->a->kind == N_NAME) {
      import_pattern(f, m, s->scope, decl->b, depth + 1);
      return;
    }
  }
  if (arg->kind == N_CONDITIONAL && depth < 16) {
    import_pattern(f, m, scope, arg->b, depth + 1);
    import_pattern(f, m, scope, arg->c, depth + 1);
    return;
  }
  File from = script_base(f, m);
  if (arg->kind == N_STRING) {
    File *file = include_url(site, &from, arg->text, 0);
    if (file && !strcmp(mime_type(file->path), "text/javascript")) {
      frontend_script(f, file->path, NULL, 0);
    }
    return;
  }
  // A dataset member names a document attribute. The script may precede
  // the element, so resolve the matching URLs after parsing all known pages.
  const char *member = arg->kind == N_GET                                 ? arg->text
                       : arg->kind == N_INDEX && arg->b->kind == N_STRING ? arg->b->text
                                                                          : NULL;
  if (member && arg->a->kind == N_GET && !strcmp(arg->a->text, "dataset")) {
    char *key = source_alloc(&f->arena, 6 + 2 * strlen(member));
    strcpy(key, "data-");
    char *out = key + 5;
    for (const char *p = member; *p; p++) {
      if (*p >= 'A' && *p <= 'Z') {
        *out++ = '-';
        *out++ = *p + 'a' - 'A';
      } else {
        *out++ = *p;
      }
    }
    *out = 0;
    ImportPattern **tail = &site->patterns;
    while (*tail) {
      tail = &(*tail)->next;
    }
    if (from.base) {
      from.base = source_text(&f->arena, from.base, strlen(from.base));
    }
    *tail = source_alloc(&f->arena, sizeof **tail);
    **tail = (ImportPattern){.attribute = key, .from = from};
    return;
  }
  Node *left = arg, *right = arg;
  while (left->kind == N_BINARY && !strcmp(left->text, "+")) {
    left = left->a;
  }
  while (right->kind == N_BINARY && !strcmp(right->text, "+")) {
    right = right->b;
  }
  const char *suffix = right->kind == N_STRING ? right->text : "";
  suffix = source_text(&f->arena, suffix, strcspn(suffix, "?#"));
  const char *prefix = "", *directory = f->entry_dir;
  if (left->kind == N_STRING && *left->text) {
    const char *path = frontend_html_path(&f->arena, left->text, from.base);
    if (!path) {
      return;
    }
    const char *base = *path == '/' ? NULL : strrchr(from.route, '/');
    const char *slash = strrchr(path, '/');
    prefix = slash ? slash + 1 : path;
    char *dir = source_alloc(&f->arena, strlen(f->entry_dir) + strlen(from.route) +
                                            strlen(path) + 3);
    sprintf(dir, "%.*s/%.*s%.*s", (int)root_prefix(f), f->entry_dir,
            base ? (int)(base - from.route + 1) : 0, from.route, (int)(prefix - path),
            path);
    char *real = host_realpath(dir);
    if (!real) {
      return;
    }
    size_t root = root_prefix(f);
    if (strncmp(real, f->entry_dir, root) || (real[root] && real[root] != '/')) {
      source_error(arg->source, arg->start, "import leaves the document root");
    }
    directory = source_text(&f->arena, real, strlen(real));
    free(real);
  }
  ImportPattern **tail = &site->patterns;
  while (*tail) {
    ImportPattern *it = *tail;
    if (!it->attribute && !strcmp(it->directory, directory) &&
        !strcmp(it->prefix, prefix) && !strcmp(it->suffix, suffix)) {
      return;
    }
    tail = &it->next;
  }
  *tail = source_alloc(&f->arena, sizeof **tail);
  **tail = (ImportPattern){.directory = directory, .prefix = prefix, .suffix = suffix};
}

static void discover_imports(Frontend *f, ImportPattern *pattern, const char *dir) {
  char **entries;
  int count = host_list(dir, &entries);
  if (count < 0) {
    zx_error("cannot read website module directory %s", dir);
  }
  for (int i = 0; i < count; i++) {
    const char *name = entries[i];
    if (*name == '.' || !strcmp(name, "node_modules") || !strcmp(name, "_zx")) {
      free(entries[i]);
      continue;
    }
    char *path = malloc(strlen(dir) + strlen(name) + 2);
    if (!path) {
      zx_error("out of memory");
    }
    sprintf(path, "%s/%s", dir, name);
    HostFileInfo st;
    if (!host_stat(path, 0, &st)) {
      const char *relative = path + strlen(pattern->directory) + 1;
      size_t length = strlen(relative), suffix = strlen(pattern->suffix);
      if (st.kind == HOST_DIRECTORY) {
        discover_imports(f, pattern, path);
      } else if (st.kind == HOST_FILE &&
                 (extension(name, ".js") || extension(name, ".mjs")) &&
                 !strncmp(relative, pattern->prefix, strlen(pattern->prefix)) &&
                 length >= suffix &&
                 !strcmp(relative + length - suffix, pattern->suffix)) {
        SourceModule *known = f->modules;
        while (known && strcmp(known->path, path)) {
          known = known->next;
        }
        if (!known || !known->classic) {
          frontend_script(f, path, NULL, 0);
        }
      }
    }
    free(path);
    free(entries[i]);
  }
  free(entries);
}

void frontend_script_call(Frontend *f, SourceModule *m, Node *call) {
  Node *arg = call->items;
  const char *name = call->a->text;
  if (!strcmp(name, "import")) {
    if (!arg || (arg->next && arg->next->next)) {
      source_error(call->source, call->start,
                   "import() requires a URL and optional options");
    }
    if (arg->kind != N_STRING) {
      import_pattern(f, m, call->scope, arg, 0);
      call->a->text = "[[import.url]]";
      return;
    }
    const char *path = frontend_script_path(f, m, arg);
    SourceModule *target = frontend_script(f, path, NULL, 0);
    call->a->text = "[[import]]";
    arg->kind = N_NUMBER;
    arg->number = target->index;
    return;
  }
  if (!strcmp(name, "eval") || !strcmp(name, "Function")) {
    Symbol *s = frontend_find(call->scope, name, 0);
    if (s && (s->builtin == FRONTEND_WINDOW_MEMBER ||
              s->builtin == FRONTEND_WINDOW_CONSTRUCTOR)) {
      source_error(call->source, call->start,
                   "dynamic script source cannot be compiled to ZX");
    }
  }
  if (strcmp(name, "URL") || !(call->flags & F_CONSTRUCT) || !arg ||
      arg->kind != N_STRING) {
    return;
  }
  Node *base = arg->next;
  if (base && base->kind == N_GET && !strcmp(base->text, "url") &&
      base->a->kind == N_GET && !strcmp(base->a->text, "meta") &&
      base->a->a->kind == N_NAME && !strcmp(base->a->a->text, "import")) {
    File from = script_base(f, m);
    include_url(f->website, &from, arg->text, 1);
  }
}

static SourceModule *inline_script(Site *site, File *file, const char *text,
                                   int classic) {
  Frontend *f = site->frontend;
  char *path = source_alloc(&f->arena, strlen(file->path) + 48);
  sprintf(path, "%s.inline-%u.js", file->path, ++site->inline_count);
  return frontend_script(f, path, text, classic);
}

static HtmlAttribute *attribute(Site *site, const char *name, const char *value,
                                const HtmlAttribute *next) {
  HtmlAttribute *a = source_alloc(&site->document_arena, sizeof *a);
  *a = (HtmlAttribute){.name = name, .value = value, .next = next};
  return a;
}

static void document_files(Site *, File *, HtmlNode *, unsigned);
static void publish_document(Site *, File *, const HtmlNode *);

static const char *embedded_document(Site *site, File *parent, const char *text,
                                     unsigned depth) {
  HtmlDocument *doc = html_document_parse(text, strlen(text));
  if (!doc) {
    zx_error("cannot parse embedded HTML in %s", parent->path);
  }
  HtmlNode root = *html_document_root(doc);
  File frame = {.path = parent->path,
                .route = parent->route,
                .base = frontend_html_head_url(&root, "base", NULL)};
  if (!frame.base) {
    frame.base = parent->base;
  }
  site->document = &frame;
  document_files(site, &frame, &root, depth + 1);
  site->document = parent;
  if (frame.changed || frame.scripted) {
    publish_document(site, &frame, &root);
    text = source_text(&site->document_arena, (const char *)frame.bytes, frame.length);
    free(frame.bytes);
    parent->changed = 1;
  }
  html_document_free(doc);
  return text;
}

static void document_attributes(Site *site, File *file, HtmlNode *node,
                                unsigned depth) {
  Arena *arena = &site->document_arena;
  const HtmlAttribute **tail = &node->attributes;
  for (const HtmlAttribute *a = node->attributes; a; a = a->next) {
    if (!strncmp(a->name, "data-", 5) && a->value && *a->value) {
      Arena *storage = &site->frontend->arena;
      DataAttribute *item = source_alloc(storage, sizeof *item);
      *item = (DataAttribute){source_text(storage, a->name, strlen(a->name)),
                              source_text(storage, a->value, strlen(a->value)),
                              site->attributes};
      site->attributes = item;
    }
    HtmlAttribute *out = attribute(site, a->name, a->value, NULL);
    *tail = out;
    tail = &out->next;
    if (!strcmp(a->name, "srcdoc") && !strcmp(node->name, "iframe")) {
      out->value = embedded_document(site, file, a->value, depth);
      continue;
    }
    if ((!strcmp(a->name, "href") || !strcmp(a->name, "src") ||
         !strcmp(a->name, "xlink:href") || !strcmp(a->name, "action") ||
         !strcmp(a->name, "formaction")) &&
        !strncasecmp(space(a->value), "javascript:", 11)) {
      zx_error("%s: javascript: URLs cannot be compiled as page scripts", file->path);
    }
    if (html_event_handler(node, a).target == HTML_NO_HANDLER) {
      continue;
    }
    char *body = source_alloc(arena, strlen(a->value) + 64);
    sprintf(body, "export function handle(event) {\n%s\n}", a->value);
    SourceModule *handler = inline_script(site, file, body, 0);
    handler->script_entry = SCRIPT_HANDLER;
    char *name = source_alloc(arena, strlen(a->name) + 9);
    sprintf(name, "data-zx-%s", a->name);
    char *id = source_alloc(arena, 16);
    sprintf(id, "%d", handler->index);
    out->name = name;
    out->value = id;
    file->scripted = 1;
  }
}

/* HTML also recognizes the legacy JavaScript MIME spellings. Keep inert
 * data blocks (notably JSON-LD) verbatim in the document. */
static int script_type(const char *type) {
  if (!type || !*space(type)) {
    return 1;
  }
  type = space(type);
  size_t len = strcspn(type, " \t\n\r\f;");
  if (len == 6 && !strncasecmp(type, "module", len)) {
    return 2;
  }
  static const char *const mime[] = {"application/javascript",
                                     "application/ecmascript",
                                     "application/x-javascript",
                                     "application/x-ecmascript",
                                     "text/javascript",
                                     "text/ecmascript",
                                     "text/jscript",
                                     "text/livescript",
                                     "text/x-ecmascript",
                                     "text/x-javascript"};
  for (size_t i = 0; i < sizeof mime / sizeof *mime; i++) {
    if (len == strlen(mime[i]) && !strncasecmp(type, mime[i], len)) {
      return 1;
    }
  }
  return len == 18 && !strncasecmp(type, "text/javascript1.", 17) && type[17] >= '0' &&
         type[17] <= '5';
}

static int script_element(Site *site, File *file, HtmlNode *node) {
  int type = script_type(html_element_attribute(node, "type"));
  if (!type) {
    return 0;
  }
  int module = type == 2;
  Arena *arena = &site->document_arena;
  const char *src = html_element_attribute(node, "src");
  if (node->ns != HTML_NS_HTML) {
    zx_error("%s: script elements outside HTML are unsupported", file->path);
  }
  SourceModule *script;
  if (src) {
    File *target = script_file(site, file, src);
    script = frontend_script(site->frontend, target->path, NULL, !module);
  } else {
    size_t length = 0;
    for (const HtmlNode *c = node->first_child; c; c = c->next_sibling) {
      length += c->data_length;
    }
    char *text = source_alloc(arena, length + 1);
    size_t at = 0;
    for (const HtmlNode *c = node->first_child; c; c = c->next_sibling) {
      memcpy(text + at, c->data, c->data_length);
      at += c->data_length;
    }
    script = inline_script(site, file, text, !module);
  }
  script->script_entry = SCRIPT_TAG;
  char *url = source_alloc(arena, 40);
  sprintf(url, "/_zx/%d.js", script->index);
  const HtmlAttribute *attrs = attribute(site, "src", url, NULL);
  for (const HtmlAttribute *a = node->attributes; a; a = a->next) {
    if (strcmp(a->name, "src") && strcmp(a->name, "integrity") &&
        (src || module || (strcmp(a->name, "async") && strcmp(a->name, "defer")))) {
      attrs = attribute(site, a->name, a->value, attrs);
    }
  }
  node->attributes = attrs;
  node->first_child = NULL;
  file->scripted = 1;
  return 1;
}

static void publish_document(Site *site, File *file, const HtmlNode *root) {
  if (!file->head || !frontend_html_document(file->path)) {
    zx_error("%s: scripts require an HTML document", file->path);
  }
  if (file->scripted) {
    HtmlNode *loader = source_alloc(&site->document_arena, sizeof *loader);
    *loader = (HtmlNode){.type = HTML_ELEMENT,
                         .name = "script",
                         .parent = file->head,
                         .attributes = attribute(site, "src", "/_zx/runtime.js", NULL),
                         .next_sibling = file->head->first_child};
    file->head->first_child = loader;
  }
  free(file->bytes);
  file->bytes = (unsigned char *)html_serialize_children(root, &file->length);
  if (!file->bytes) {
    zx_error("cannot serialize website document %s", file->path);
  }
}

static void srcset(Site *site, File *file, const char *p) {
  while (p && *(p = space(p))) {
    const char *start = p;
    p += strcspn(p, " \r\n\t\f");
    const char *end = p;
    while (end > start && end[-1] == ',') {
      end--;
    }
    include_url(site, file, source_text(&site->frontend->arena, start, end - start), 1);
    if (p == end) {
      p += strcspn(p, ",");
      p += !!*p;
    }
  }
}

static void document_files(Site *site, File *file, HtmlNode *parent, unsigned depth) {
  if (depth > 256) {
    zx_error("website document nesting is too deep: %s", file->path);
  }
  // Rewrite a transient tree and keep the parser's owned nodes immutable.
  const HtmlNode **tail = &parent->first_child;
  for (const HtmlNode *input = parent->first_child; input;
       input = input->next_sibling) {
    HtmlNode *n = source_alloc(&site->document_arena, sizeof *n);
    *n = *input;
    n->parent = parent;
    n->next_sibling = NULL;
    *tail = n;
    if (n->type != HTML_ELEMENT) {
      tail = &n->next_sibling;
      continue;
    }
    const char *tag = n->name;
    if (!strcmp(tag, "head")) {
      file->head = n;
    }
    const char *href = html_element_attribute(n, "href");
    const char *rel = html_element_attribute(n, "rel");
    const char *as = html_element_attribute(n, "as");
    if (!strcmp(tag, "link") && rel &&
        (!strcasecmp(rel, "modulepreload") ||
         (!strcasecmp(rel, "preload") && as && !strcasecmp(as, "script")))) {
      /* This dependency is linked into the same image as its importer. */
      *tail = NULL;
      file->changed = 1;
      continue;
    }
    tail = &n->next_sibling;
    document_attributes(site, file, n, depth);
    if (!strcmp(tag, "script") && script_element(site, file, n)) {
      continue;
    }
    if (href && strcmp(tag, "base") && !(rel && !strcasecmp(rel, "canonical"))) {
      int linked = !strcmp(tag, "link");
      File *target = include_url(site, file, href,
                                 linked && rel && strcasecmp(rel, "alternate") &&
                                     strcasecmp(rel, "preconnect") &&
                                     strcasecmp(rel, "dns-prefetch"));
      if (target && rel && !strcasecmp(rel, "manifest")) {
        target->manifest = 1;
      }
    }
    include_url(site, file, html_element_attribute(n, "src"), 1);
    include_url(site, file, html_element_attribute(n, "poster"), 1);
    srcset(site, file, html_element_attribute(n, "srcset"));
    if (!strcmp(tag, "link")) {
      srcset(site, file, html_element_attribute(n, "imagesrcset"));
    }
    if (n->ns == HTML_NS_SVG) {
      include_url(site, file, html_element_attribute(n, "xlink:href"), 1);
    }
    if (!strcmp(tag, "form")) {
      include_url(site, file, html_element_attribute(n, "action"), 0);
    }
    include_url(site, file, html_element_attribute(n, "formaction"), 0);
    if (!strcmp(tag, "object")) {
      include_url(site, file, html_element_attribute(n, "data"), 1);
    }
    if (!strcmp(tag, "meta")) {
      const char *key = html_element_attribute(n, "property");
      if (!key) {
        key = html_element_attribute(n, "name");
      }
      if (key && (!strcmp(key, "og:image") || !strcmp(key, "twitter:image"))) {
        include_url(site, file, html_element_attribute(n, "content"), 1);
      }
    }
    if (!strcmp(tag, "input") && html_element_attribute(n, "value")) {
      const char *name = html_element_attribute(n, "name");
      if (name && !strcmp(name, "redirect")) {
        include_url(site, file, html_element_attribute(n, "value"), 0);
      }
    }
    const char *style = html_element_attribute(n, "style");
    if (style) {
      stylesheet(site, file, style);
    }
    if (!strcmp(tag, "style")) {
      for (const HtmlNode *c = n->first_child; c; c = c->next_sibling) {
        if (c->type == HTML_TEXT) {
          stylesheet(site, file, c->data);
        }
      }
    }
    document_files(site, file, n, depth + 1);
    if (n->template_content) {
      HtmlNode *content = source_alloc(&site->document_arena, sizeof *content);
      *content = *n->template_content;
      n->template_content = content;
      document_files(site, file, content, depth + 1);
    }
  }
}

static void manifest_files(Site *site, File *file, const char *text) {
  ZxRuntime *r = site->frontend->runtime;
  ZxValue manifest = zx_json_parse(r, zx_utf8(r, text), 0);
  ZxValue start = zx_get(r, manifest, zx_utf8(r, "start_url"));
  if (start.type == ZX_STRING) {
    char *url = zx_to_utf8(r, start);
    include_url(site, file, url, 0);
    free(url);
  }
  const char *groups[] = {"icons", "screenshots"};
  for (size_t i = 0; i < 2; i++) {
    ZxValue items = zx_get(r, manifest, zx_utf8(r, groups[i]));
    if (items.type == ZX_ARRAY) {
      for (size_t j = 0; j < items.heap->length; j++) {
        ZxValue src = zx_get(r, items.heap->items[j], zx_utf8(r, "src"));
        if (src.type == ZX_STRING) {
          char *url = zx_to_utf8(r, src);
          include_url(site, file, url, 1);
          free(url);
        }
      }
    }
  }
}

static void read_file(Frontend *f, File *file) {
  FILE *in = frontend_open(f, file->path);
  if (!in || fseek(in, 0, SEEK_END) || ftell(in) < 0) {
    zx_error("cannot read website resource %s", file->path);
  }
  size_t size = ftell(in);
  rewind(in);
  unsigned char *bytes = malloc(size + 1);
  if (!bytes || fread(bytes, 1, size, in) != size || fclose(in)) {
    zx_error("cannot load website resource %s", file->path);
  }
  bytes[size] = 0;
  file->bytes = bytes;
  file->length = size;
}

static uint32_t pack_file(Frontend *f, File *file) {
  ZxProgram *p = &f->runtime->program;
  unsigned char *bytes = file->bytes;
  size_t size = file->length;
  const char *mime = mime_type(file->path);
  /* The view and the site should share the same binary pictures. */
  for (uint32_t i = 0; i < p->resource_count; i++) {
    ZxResource *r = &p->resources[i];
    if (r->length == size && !strcmp(r->mime, mime) && !memcmp(r->bytes, bytes, size)) {
      free(bytes);
      return i;
    }
  }
  return zx_resource_append(f->runtime, mime, bytes, size);
}

void frontend_website(Frontend *f) {
  const char *path = f->entry->path;
  if (!frontend_html_document(path)) {
    return;
  }
  Site *site = f->website = source_alloc(&f->arena, sizeof *site);
  site->frontend = f;
  site->tail = &site->files;
  include_url(site, NULL, strrchr(path, '/') + 1, 1);
  File **cursor = &site->files;
  ImportPattern **pending = &site->patterns;
  while (*cursor || *pending) {
    if (!*cursor) {
      // All known tags now have a script type. New modules may themselves
      // reference other assets or introduce additional import patterns.
      ImportPattern *pattern = *pending;
      pending = &pattern->next;
      if (pattern->attribute) {
        for (DataAttribute *a = site->attributes; a; a = a->next) {
          if (!strcmp(a->name, pattern->attribute)) {
            File *module = include_url(site, &pattern->from, a->value, 0);
            if (module && !strcmp(mime_type(module->path), "text/javascript")) {
              frontend_script(f, module->path, NULL, 0);
            }
          }
        }
      } else {
        discover_imports(f, pattern, pattern->directory);
      }
      continue;
    }
    File *file = *cursor;
    cursor = &file->next;
    const char *mime = mime_type(file->path);
    if (!strcmp(mime, "text/javascript")) {
      continue;
    }
    read_file(f, file);
    const char *text = (const char *)file->bytes;
    if (!strcmp(mime, "text/html") || !strcmp(mime, "image/svg+xml")) {
      HtmlDocument *doc = html_document_parse(text, file->length);
      if (!doc) {
        zx_error("cannot parse website document %s", file->path);
      }
      const HtmlNode *root = html_document_root(doc);
      if (file == site->files) {
        const char *href = frontend_html_head_url(root, "link", "canonical");
        if (href &&
            (!strncasecmp(href, "https://", 8) || !strncasecmp(href, "http://", 7))) {
          const char *host = strstr(href, "://") + 3;
          site->origin =
              source_text(&f->arena, href, host - href + strcspn(host, "/?#"));
        }
      }
      file->base = frontend_html_head_url(root, "base", NULL);
      if (site->origin && file->base &&
          !strncasecmp(file->base, site->origin, strlen(site->origin)) &&
          file->base[strlen(site->origin)] == '/') {
        file->base += strlen(site->origin);
      }
      site->document = file;
      HtmlNode document = *root;
      document_files(site, file, &document, 0);
      site->document = NULL;
      if (file->scripted || file->changed) {
        publish_document(site, file, &document);
      }
      source_free(&site->document_arena);
      file->head = NULL;
      file->base = NULL;
      html_document_free(doc);
    } else if (!strcmp(mime, "text/css")) {
      stylesheet(site, file, text);
    } else if (file->manifest || extension(file->path, ".webmanifest")) {
      manifest_files(site, file, text);
    }
  }
}

void frontend_pack_website(Frontend *f) {
  if (!f->website) {
    return;
  }
  ZxRuntime *r = f->runtime;
  ZxValue routes = zx_array(r, NULL, 0), scripts = zx_array(r, NULL, 0);
  for (File *file = f->website->files; file; file = file->next) {
    if (!file->bytes) {
      continue;
    }
    ZxValue pair[] = {zx_utf8(r, file->route), zx_number(pack_file(f, file))};
    zx_set(r, routes, zx_number(routes.heap->length), zx_array(r, pair, 2));
  }
  ZxValue bindings = zx_array(r, NULL, 0);
  for (SourceModule *m = f->modules; m; m = m->next) {
    if (!m->script) {
      continue;
    }
    ZxValue name = zx_utf8(r, m->path + root_prefix(f) + 1);
    const char *role = m->script_entry == SCRIPT_TAG && !m->classic && !m->inline_script
                           ? "module"
                       : m->script_entry == SCRIPT_TAG     ? "tag"
                       : m->script_entry == SCRIPT_HANDLER ? "handler"
                       : m->script_entry == SCRIPT_IMPORT  ? "import"
                                                           : "dependency";
    ZxValue entry[] = {zx_number(m->index), name, zx_utf8(r, role)};
    zx_set(r, scripts, zx_number(scripts.heap->length), zx_array(r, entry, 3));
    for (Symbol *s = m->scope->symbols; s; s = s->next) {
      if (s->module != m || s->is_type || s->slot < 0) {
        continue;
      }
      Node *n = s->declaration;
      const char *kind;
      const char *binding_name = s->name;
      Symbol *target = frontend_resolve(s);
      if (target->module != m && (n->kind == N_EXPORT || (n->flags & F_EXPORT))) {
        ZxValue record[] = {name, zx_number(s->slot), zx_utf8(r, "reexport"),
                            zx_utf8(r, target->module->path + root_prefix(f) + 1),
                            zx_number(target->slot)};
        zx_set(r, bindings, zx_number(bindings.heap->length), zx_array(r, record, 5));
        continue;
      }
      if (s->namespace_module) {
        kind = "namespace";
        binding_name = s->namespace_module->path + root_prefix(f) + 1;
      } else if (n->kind == N_NAME) {
        if (!strcmp(s->name, "[[import.url]]")) {
          kind = m->inline_script ? "documentImport" : "moduleImport";
        } else if (!strcmp(s->name, "[[import]]")) {
          kind = "import";
        } else if (!strcmp(s->name, "[[import.meta]]")) {
          if (m->classic) {
            source_error(n->source, n->start, "import.meta requires a module script");
          }
          kind = m->inline_script ? "documentMeta" : "moduleMeta";
        } else if (!strcmp(s->name, "this")) {
          kind = m->classic ? "window" : "undefined";
        } else {
          kind = "reference";
        }
      } else if (s->script_initializer) {
        int constant = n->flags & F_CONST;
        if (m->classic) {
          kind = constant ? "const" : "lexical";
        } else {
          kind = constant ? "moduleConst" : "moduleLet";
        }
      } else if (m->classic && (n->kind == N_FUNCTION || (n->flags & F_VAR))) {
        kind = "var";
      } else {
        continue;
      }
      ZxValue record[] = {name, zx_number(s->slot), zx_utf8(r, kind),
                          zx_utf8(r, binding_name), zx_number(s->script_initializer)};
      zx_set(r, bindings, zx_number(bindings.heap->length),
             zx_array(r, record, s->script_initializer ? 5 : 4));
    }
  }
  ZxValue keys[] = {zx_utf8(r, "files"), zx_utf8(r, "scripts"), zx_utf8(r, "bindings")};
  ZxValue values[] = {routes, scripts, bindings};
  char *json = zx_to_utf8(r, zx_json_stringify(r, zx_object(r, keys, values, 3)));
  zx_resource_append(r, "application/vnd.ziran.site+json", (unsigned char *)json,
                     strlen(json));
}

/* Manifest ids belong to the document, while the linker can reorder or drop
 * modules. Match by the published module name for both source and .zx builds. */
ZxProgram frontend_website_scripts(Arena *arena, ZxRuntime *r) {
  const ZxProgram *p = &r->program;
  const ZxResource *index = &p->resources[p->resource_count - 1];
  ZxValue manifest =
      zx_json_parse(r, zx_utf8_bytes(r, (const char *)index->bytes, index->length), 0);
  ZxValue scripts = zx_get(r, manifest, zx_utf8(r, "scripts"));
  if (scripts.type != ZX_ARRAY) {
    zx_error("rebuild this website from HTML to compile page scripts into ZX");
  }
  if (!scripts.heap->length) {
    return (ZxProgram){0};
  }
  ZxValue names = zx_object(r, NULL, NULL, 0);
  for (size_t i = 0; i < scripts.heap->length; i++) {
    ZxValue entry = scripts.heap->items[i];
    if (entry.type != ZX_ARRAY || entry.heap->length != 3 ||
        entry.heap->items[1].type != ZX_STRING) {
      zx_error("invalid website script record");
    }
    zx_set(r, names, entry.heap->items[1], zx_boolean(1));
  }
  unsigned char *selected = source_alloc(arena, p->module_count);
  size_t count = 0;
  for (uint32_t i = 0; i < p->module_count; i++) {
    ZxValue name = p->strings[p->modules[i].id];
    selected[i] = zx_get(r, names, name).type == ZX_BOOLEAN;
    count += selected[i];
  }
  if (count != scripts.heap->length) {
    zx_error("invalid website script module list");
  }
  return frontend_script_image(arena, p, selected);
}
