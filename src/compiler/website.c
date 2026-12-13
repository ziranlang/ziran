/* Preserve the public URL graph alongside the executable ZX view. A browser
 * needs document bytes (including the head and parser-ordered scripts), not
 * just the elements that a native window paints. Only referenced files enter
 * the image. The last resource maps URL paths to already linked resources. */
#include "frontend.h"
#include "../ui/html/document.h"
#include "../zx/json.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

typedef struct File File;

struct File {
  const char *path, *route, *base;
  uint32_t index;
  int manifest;
  File *next;
};

typedef struct {
  Frontend *frontend;
  const char *origin;
  File *files, **tail;
} Site;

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
  size_t root = strlen(f->entry_dir);
  char *file = source_alloc(&f->arena, root + prefix + strlen(path) + 16);
  sprintf(file, "%s/%.*s%s", f->entry_dir, (int)prefix, from ? from->route : "",
          *path == '/' ? path + 1 : path);
  struct stat st;
  if (!stat(file, &st) && S_ISDIR(st.st_mode)) {
    strcat(file, "/index.html");
  }
  char *real = realpath(file, NULL);
  if (!real || stat(real, &st) || !S_ISREG(st.st_mode)) {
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

/* Discover literal module and asset references without compiling the host
 * script as a ZX entry. Use the JS lexer for strings, comments and escapes.
 * Computed URLs and bare imports belong to the browser's module map. */
static void module_urls(Site *site, File *file, const char *text) {
  if (!strstr(text, "import") && !strstr(text, "export")) {
    return;
  }
  Arena arena = {0};
  Source input = {file->path, text, strlen(text), &arena};
  Lexer l = {.source = &input};
  int operand = 1;
  for (lex_next(&l); l.token.kind != TOK_END; lex_next(&l)) {
    if (token_is(&l, "`")) {
      const char *end = quoted_end(text + l.token.start);
      l.at = end - text + !!*end;
      operand = 0;
      continue;
    }
    if (operand && (token_is(&l, "/") || token_is(&l, "/="))) {
      /* The lexer leaves division versus RegExp to the expression parser. */
      int bracket = 0;
      for (const char *p = text + l.token.start + 1; *p && *p != '\n'; p++) {
        if (*p == '\\' && p[1]) {
          p++;
        } else if (*p == '/' && !bracket) {
          l.at = p - text + 1;
          break;
        } else if (*p == '[' || *p == ']') {
          bracket = *p == '[';
        }
      }
      operand = 0;
      continue;
    }
    operand =
        (l.token.kind == TOK_OPERATOR && !token_is(&l, ")") && !token_is(&l, "]") &&
         !token_is(&l, "}") && !token_is(&l, "++") && !token_is(&l, "--")) ||
        token_is(&l, "return") || token_is(&l, "throw");
    int asset = token_is(&l, "URL"), import = token_is(&l, "import");
    if (!asset && !import && !token_is(&l, "from")) {
      continue;
    }
    Lexer look = l;
    lex_next(&look);
    int call = (asset || import) && token_take(&look, "(");
    if (look.token.kind != TOK_STRING) {
      continue;
    }
    const char *url = look.token.text;
    if (asset) {
      lex_next(&look);
      if (!call || !token_take(&look, ",") || !token_take(&look, "import") ||
          !token_take(&look, ".") || !token_take(&look, "meta") ||
          !token_take(&look, ".") || !token_is(&look, "url")) {
        continue;
      }
    } else if (call) {
      lex_next(&look);
      if (!token_is(&look, ")") && !token_is(&look, ",")) {
        continue;
      }
    }
    if (asset || *url == '.' || *url == '/' || strstr(url, "://")) {
      include_url(site, file, url, 1);
    }
  }
  source_free(&arena);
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

static void document_files(Site *site, File *file, const HtmlNode *parent,
                           unsigned depth) {
  if (depth > 256) {
    zx_error("website document nesting is too deep: %s", file->path);
  }
  for (const HtmlNode *n = parent->first_child; n; n = n->next_sibling) {
    if (n->type != HTML_ELEMENT) {
      continue;
    }
    const char *tag = n->name;
    const char *href = html_element_attribute(n, "href");
    const char *rel = html_element_attribute(n, "rel");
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
    if (!strcmp(tag, "style") || !strcmp(tag, "script")) {
      const char *type = html_element_attribute(n, "type");
      for (const HtmlNode *c = n->first_child; c; c = c->next_sibling) {
        if (c->type == HTML_TEXT && !strcmp(tag, "style")) {
          stylesheet(site, file, c->data);
        } else if (c->type == HTML_TEXT &&
                   (!type || !*type || !strcasecmp(type, "module") ||
                    !strcasecmp(type, "text/javascript") ||
                    !strcasecmp(type, "application/javascript"))) {
          module_urls(site, file, c->data);
        }
      }
    }
    document_files(site, file, n, depth + 1);
    if (n->template_content) {
      document_files(site, file, n->template_content, depth + 1);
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

static uint32_t pack_file(Site *site, File *file) {
  Frontend *f = site->frontend;
  ZxProgram *p = &f->runtime->program;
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
  Site site = {.frontend = f};
  site.tail = &site.files;
  include_url(&site, NULL, strrchr(path, '/') + 1, 1);
  ZxRuntime *r = f->runtime;
  ZxValue routes = zx_array(r, NULL, 0);
  for (File *file = site.files; file; file = file->next) {
    file->index = pack_file(&site, file);
    ZxResource resource = r->program.resources[file->index];
    const char *text = (const char *)resource.bytes;
    if (!strcmp(resource.mime, "text/html") ||
        !strcmp(resource.mime, "image/svg+xml")) {
      HtmlDocument *doc = html_document_parse(text, resource.length);
      if (!doc) {
        zx_error("cannot parse website document %s", file->path);
      }
      const HtmlNode *root = html_document_root(doc);
      if (file == site.files) {
        const char *href = frontend_html_head_url(root, "link", "canonical");
        if (href &&
            (!strncasecmp(href, "https://", 8) || !strncasecmp(href, "http://", 7))) {
          const char *host = strstr(href, "://") + 3;
          site.origin =
              source_text(&f->arena, href, host - href + strcspn(host, "/?#"));
        }
      }
      file->base = frontend_html_head_url(root, "base", NULL);
      if (site.origin && file->base &&
          !strncasecmp(file->base, site.origin, strlen(site.origin)) &&
          file->base[strlen(site.origin)] == '/') {
        file->base += strlen(site.origin);
      }
      document_files(&site, file, root, 0);
      file->base = NULL;
      html_document_free(doc);
    } else if (!strcmp(resource.mime, "text/css")) {
      stylesheet(&site, file, text);
    } else if (!strcmp(resource.mime, "text/javascript")) {
      module_urls(&site, file, text);
    } else if (file->manifest || extension(file->path, ".webmanifest")) {
      manifest_files(&site, file, text);
    }
    ZxValue pair[] = {zx_utf8(r, file->route), zx_number(file->index)};
    zx_set(r, routes, zx_number(routes.heap->length), zx_array(r, pair, 2));
  }
  char *json = zx_to_utf8(r, zx_json_stringify(r, routes));
  zx_resource_append(r, "application/vnd.ziran.site+json", (unsigned char *)json,
                     strlen(json));
}
