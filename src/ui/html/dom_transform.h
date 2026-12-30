/* XSLT with the system's libxslt. The page library does the rest, in library/xslt.js.
 * The functions of libxml2 come from there too: a document has to stay within one copy.
 */
#include <libxml/parser.h>

typedef struct {
  void *library;
  xmlDoc *(*read)(const char *, int, const char *, const char *, int);
  void (*free_document)(xmlDoc *);
  void *(*compile)(xmlDoc *);
  void (*free_sheet)(void *);
  void *(*context)(void *, xmlDoc *);
  void (*free_context)(void *);
  int (*quote)(void *, const char **);
  xmlDoc *(*apply)(void *, xmlDoc *, const char **, const char *, void *, void *);
  int (*save)(xmlChar **, int *, xmlDoc *, void *);
  void (*report)(void *, void (*)(void *, const char *, ...));
  void (*loader)(void *(*)(const xmlChar *, void *, int, void *, int));
} Transformer;

static void transform_silent(void *context, const char *format, ...) {
  (void)context;
  (void)format;
}

/* A style sheet gets no other files. */
static void *transform_no_files(const xmlChar *name, void *names, int options,
                                void *context, int type) {
  (void)name;
  (void)names;
  (void)options;
  (void)context;
  (void)type;
  return NULL;
}

static const Transformer *transformer(void) {
  static Transformer t;
  if (t.library) {
    return &t;
  }
  void *library = dlopen("libxslt.so.1", RTLD_NOW | RTLD_LOCAL);
  if (!library) {
    zx_error("XSLT needs the library libxslt.so.1");
  }

  const struct {
    const char *name;
    void *at;
  } parts[] = {{"xmlReadMemory", &t.read},
               {"xmlFreeDoc", &t.free_document},
               {"xsltParseStylesheetDoc", &t.compile},
               {"xsltFreeStylesheet", &t.free_sheet},
               {"xsltNewTransformContext", &t.context},
               {"xsltFreeTransformContext", &t.free_context},
               {"xsltQuoteUserParams", &t.quote},
               {"xsltApplyStylesheetUser", &t.apply},
               {"xsltSaveResultToString", &t.save},
               {"xsltSetGenericErrorFunc", &t.report},
               {"xsltSetLoaderFunc", &t.loader}};

  for (size_t i = 0; i < sizeof parts / sizeof *parts; i++) {
    void *found = dlsym(library, parts[i].name);
    if (!found) {
      dlclose(library);
      zx_error("libxslt has no %s", parts[i].name);
    }
    memcpy(parts[i].at, &found, sizeof found);
  }
  t.report(NULL, transform_silent);
  t.loader(transform_no_files);
  t.library = library;
  return &t;
}

/* The text that the style sheet ARGS[0] makes of the document ARGS[1] with the names
 * and values in ARGS[2], or null. All are texts. */
static ZxValue transform_text(ZxRuntime *r, const ZxValue *args) {
  const Transformer *t = transformer();

  enum { OPTIONS = XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING };

  char *texts[2] = {zx_to_utf8(r, args[0]), zx_to_utf8(r, args[1])};
  xmlDoc *documents[2];
  for (int i = 0; i < 2; i++) {
    documents[i] = t->read(texts[i], (int)strlen(texts[i]), NULL, "UTF-8",
                           OPTIONS | (i ? 0 : XML_PARSE_NOENT | XML_PARSE_NOCDATA));
    free(texts[i]);
  }
  void *sheet = documents[0] ? t->compile(documents[0]) : NULL, *context = NULL;
  xmlDoc *made = NULL;
  xmlChar *text = NULL;
  int length = 0;
  size_t count = args[2].heap->length;
  char **given = calloc(count + 1, sizeof *given);
  if (sheet && documents[1] && given) {
    for (size_t i = 0; i < count; i++) {
      given[i] = zx_to_utf8(r, args[2].heap->items[i]);
    }
    context = t->context(sheet, documents[1]);
    if (context && !t->quote(context, (const char **)given)) {
      made = t->apply(sheet, documents[1], NULL, NULL, NULL, context);
    }
  }
  ZxValue result = zx_null();
  if (made && !t->save(&text, &length, made, sheet)) {
    result = zx_utf8_bytes(r, text ? (const char *)text : "", (size_t)length);
  }
  for (size_t i = 0; given && i < count; i++) {
    free(given[i]);
  }
  free(given);
  xmlFree(text);
  if (context) {
    t->free_context(context);
  }
  if (made) {
    t->free_document(made);
  }
  if (sheet) {
    t->free_sheet(sheet); /* With its document. */
  } else if (documents[0]) {
    t->free_document(documents[0]);
  }
  if (documents[1]) {
    t->free_document(documents[1]);
  }
  return result;
}
