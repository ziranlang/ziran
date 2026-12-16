/* Intl interfaces are supplied by the pinned standard library. The value
 * namespace supplies constructor signatures and overloaded formatting methods. */
static Type *intl_interface(Frontend *f, const char *name) {
  Node use = {.text = name};
  Type *type = frontend_library_type(f, f->library, &use);
  if (!type) {
    zx_error("missing Intl declaration %s", name);
  }
  return type;
}

Type *frontend_locales_argument(Frontend *f) {
  return intl_interface(f, "Intl.LocalesArgument");
}

/* Use the ordinary template literal matcher for the ES2023 number format
 * signatures. An arbitrary string is not a StringNumericLiteral. */
static Type *intl_numeric_string(Frontend *f) {
  static const char text[] = "`${number}` | 'Infinity' | '-Infinity' | '+Infinity'";
  Source *source = source_alloc(&f->arena, sizeof *source);
  source->arena = &f->arena;
  source->path = "Intl.StringNumericLiteral";
  source->text = text;
  source->length = sizeof text - 1;
  extern Node *compiler_parse_type(Source *);
  return frontend_type(f, f->library, compiler_parse_type(source));
}

static Type *intl_namespace(Frontend *f) {
  static const char *const families[] = {
      "Collator", "DateTimeFormat", "DisplayNames", "DurationFormat",     "ListFormat",
      "Locale",   "NumberFormat",   "PluralRules",  "RelativeTimeFormat", "Segmenter"};
  Type *ns = frontend_primitive(f, ZX_OBJECT),
       *string = frontend_primitive(f, ZX_STRING),
       *number = frontend_primitive(f, ZX_NUMBER), *strings = array(f, string);
  Type *locales = frontend_locales_argument(f);
  for (size_t i = 0; i < sizeof families / sizeof *families; i++) {
    const char *family = families[i];
    char name[64];
    snprintf(name, sizeof name, "Intl.%s", family);
    Type *value = intl_interface(f, source_text(&f->arena, name, strlen(name)));
    int locale = !strcmp(family, "Locale"), date = !strcmp(family, "DateTimeFormat"),
        numeric = !strcmp(family, "NumberFormat");
    if (date || numeric) {
      Type *input = date ? frontend_union(f, number, date_type(f))
                         : frontend_union(f, number, frontend_bigint(f));
      Type *part =
          intl_interface(f, date ? "Intl.DateTimeFormatPart" : "Intl.NumberFormatPart");
      Type *range = intl_interface(f, date ? "Intl.DateTimeRangeFormatPart"
                                           : "Intl.NumberRangeFormatPart");
      /* Date formatting and the ES2018 number parts overload allow an
       * omitted or explicitly undefined value. Range endpoints are required. */
      Type *optional = frontend_union(f, input, frontend_undefined(f));
      Type *format = library_function(f, string, date ? 0 : 1, date ? optional : number,
                                      NULL, NULL);
      Type *parts = library_function(f, array(f, part), 0, optional, NULL, NULL);
      if (numeric) {
        input = frontend_union(f, input, intl_numeric_string(f));
        format->next = library_function(f, string, 1, input, NULL, NULL);
        parts->next = library_function(f, parts->result, 1, input, NULL, NULL);
      }
      property(f, value, "format", format, 0);
      property(f, value, "formatToParts", parts, 0);
      property(f, value, "formatRange",
               library_function(f, string, 2, input, input, NULL), 0);
      property(f, value, "formatRangeToParts",
               library_function(f, array(f, range), 2, input, input, NULL), 0);
    } else if (!strcmp(family, "ListFormat")) {
      Type *part = frontend_primitive(f, ZX_OBJECT);
      property(f, part, "type", string, 0);
      property(f, part, "value", string, 0);
      property(f, value, "format", library_function(f, string, 1, strings, NULL, NULL),
               0);
      property(f, value, "formatToParts",
               library_function(f, array(f, part), 1, strings, NULL, NULL), 0);
    }
    snprintf(name, sizeof name, "Intl.%sOptions", family);
    Type *options = intl_interface(f, source_text(&f->arena, name, strlen(name)));
    Type *ctor = library_function(f, value,
                                  locale                            ? 1
                                  : !strcmp(family, "DisplayNames") ? 2
                                                                    : 0,
                                  locale ? frontend_union(f, string, value) : locales,
                                  options, NULL);
    ctor->constructor = 1;
    property(f, ctor, "prototype", value, 0);
    if (!locale) {
      int optional_locales = !strcmp(family, "DisplayNames") ||
                             !strcmp(family, "RelativeTimeFormat") ||
                             !strcmp(family, "DurationFormat");
      property(f, ctor, "supportedLocalesOf",
               library_function(f, strings, !optional_locales, locales,
                                frontend_primitive(f, ZX_OBJECT), NULL),
               0);
    }
    property(f, ns, family, ctor, 0);
  }
  property(f, ns, "getCanonicalLocales",
           library_function(f, strings, 0, locales, NULL, NULL), 0);
  property(f, ns, "supportedValuesOf",
           library_function(f, strings, 1, string, NULL, NULL), 0);
  return ns;
}
