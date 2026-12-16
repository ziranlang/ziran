/* Intl.Locale instances expose their canonical language tag through their
 * bound toString method. Share its conversion with primitive methods. */
static ZxValue locale_text(ZxRuntime *r, ZxValue value) {
  return value.type == ZX_OBJECT ? zx_call(r, read_field(r, value, "toString"), NULL, 0)
                                 : value;
}

static ZxValue first_locale(ZxRuntime *r, ZxValue locale) {
  if (locale.type == ZX_ARRAY) {
    locale = locale.heap->length ? locale.heap->items[0] : zx_void();
  }
  return locale_text(r, locale);
}

/* ICU supplies locale data and Unicode algorithms. Resolve its versioned C
 * entry points on Linux as for Date's time zone names. A runtime owns the
 * intrinsic objects. No mutable locale settings are process-wide. */
#if defined(ZX_ICU_ZONE) && U_ICU_VERSION_MAJOR_NUM >= 74
#include <pthread.h>
#include <unicode/ubrk.h>
#include <unicode/uchar.h>
#include <unicode/ucol.h>
#include <unicode/ucurr.h>
#include <unicode/udateintervalformat.h>
#include <unicode/uldnames.h>
#include <unicode/ulistformatter.h>
#include <unicode/ulocbuilder.h>
#include <unicode/unorm2.h>
#include <unicode/unumberformatter.h>
#include <unicode/unumberrangeformatter.h>
#include <unicode/unumsys.h>
#include <unicode/upluralrules.h>
#include <unicode/ureldatefmt.h>
static pthread_once_t intl_once = PTHREAD_ONCE_INIT;
static void *intl_library;

static void intl_load(void) {
  intl_library = dlopen("libicui18n.so." U_ICU_VERSION_SHORT, RTLD_NOW | RTLD_LOCAL);
}

static void *intl_lookup(const char *name) {
  pthread_once(&intl_once, intl_load);
  void *address = intl_library ? dlsym(intl_library, name) : NULL;
  if (!address) {
    zx_error("missing ICU operation %s", name);
  }
  return address;
}

#define INTL_STRINGIFY_(name) #name
#define INTL_STRINGIFY(name) INTL_STRINGIFY_(name)
#define ICU(name) ((__typeof__(&name))intl_lookup(INTL_STRINGIFY(name)))

static void intl_check(ZxRuntime *r, UErrorCode error) {
  if (U_FAILURE(error)) {
    ZxValue reason = zx_utf8(r, ICU(u_errorName)(error));
    zx_throw(r, error_new(r, ZX_BUILTIN_RANGE_ERROR, &reason, 1));
  }
}

static void intl_put(ZxRuntime *r, ZxValue obj, const char *key, ZxValue value) {
  put_field(r, obj, zx_utf8(r, key), value);
}

static ZxValue intl_option(ZxRuntime *r, ZxValue options, const char *key) {
  return options.type == ZX_OBJECT ? read_field(r, options, key) : zx_void();
}

static int intl_option_is(ZxRuntime *r, ZxValue options, const char *key,
                          const char *expected) {
  return named(intl_option(r, options, key), expected);
}

static ZxValue intl_tag(ZxRuntime *r, const char *id) {
  char text[512];
  UErrorCode error = U_ZERO_ERROR;
  ICU(uloc_toLanguageTag)(id, text, sizeof text, 1, &error);
  intl_check(r, error);
  return zx_utf8(r, text);
}

static void intl_locale_id(ZxRuntime *r, ZxValue value, ZxValue options, char id[512]) {
  value = locale_text(r, value);
  if (value.type != ZX_STRING) {
    property_error(r, "expected a locale identifier");
  }
  UErrorCode error = U_ZERO_ERROR;
  ULocaleBuilder *builder = ICU(ulocbld_open)();
  if (!builder) {
    zx_error("cannot open ICU locale builder");
  }
  char *tag = zx_to_utf8(r, value);
  ICU(ulocbld_setLanguageTag)(builder, tag, -1);
  free(tag);
  static const char *const keys[] = {"language",  "region",          "script",
                                     "calendar",  "caseFirst",       "collation",
                                     "hourCycle", "numberingSystem", "numeric"};
  static const char *const codes[] = {NULL, NULL, NULL, "ca", "kf",
                                      "co", "hc", "nu", "kn"};
  for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
    ZxValue option = intl_option(r, options, keys[i]);
    if (option.type == ZX_VOID) {
      continue;
    }
    char *text = zx_to_utf8(r, option);
    if (i == 0) {
      ICU(ulocbld_setLanguage)(builder, text, -1);
    } else if (i == 1) {
      ICU(ulocbld_setRegion)(builder, text, -1);
    } else if (i == 2) {
      ICU(ulocbld_setScript)(builder, text, -1);
    } else {
      ICU(ulocbld_setUnicodeLocaleKeyword)(builder, codes[i], -1, text, -1);
    }
    free(text);
  }
  ICU(ulocbld_buildLocaleID)(builder, id, 512, &error);
  ICU(ulocbld_close)(builder);
  intl_check(r, error);
}

static int intl_available(const char *id) {
  char current[512];
  UErrorCode error = U_ZERO_ERROR;
  ICU(uloc_getBaseName)(id, current, sizeof current, &error);
  int count = ICU(uloc_countAvailable)();
  while (U_SUCCESS(error) && *current) {
    for (int i = 0; i < count; i++) {
      if (!strcmp(current, ICU(uloc_getAvailable)(i))) {
        return 1;
      }
    }
    char parent[512];
    ICU(uloc_getParent)(current, parent, sizeof parent, &error);
    if (U_FAILURE(error)) {
      break;
    }
    strcpy(current, parent);
  }
  return 0;
}

static void intl_add_unique(ZxRuntime *r, ZxValue list, ZxValue value) {
  if (!has_key(list, value, list.heap->length)) {
    zx_set(r, list, zx_number(list.heap->length), value);
  }
}

static ZxValue intl_locales(ZxRuntime *r, ZxValue requested, int supported) {
  ZxValue result = zx_array(r, NULL, 0);
  size_t count =
      requested.type == ZX_ARRAY ? requested.heap->length : requested.type != ZX_VOID;
  for (size_t i = 0; i < count; i++) {
    ZxValue item = requested.type == ZX_ARRAY ? requested.heap->items[i] : requested;
    char id[512];
    intl_locale_id(r, item, zx_void(), id);
    if (!supported || intl_available(id)) {
      intl_add_unique(r, result, intl_tag(r, id));
    }
  }
  return result;
}

static int intl_order(const void *left, const void *right) {
  const ZxHeap *a = ((const ZxValue *)left)->heap, *b = ((const ZxValue *)right)->heap;
  for (size_t i = 0; i < a->length && i < b->length; i++) {
    if (a->text[i] != b->text[i]) {
      return (int)a->text[i] - b->text[i];
    }
  }
  return (a->length > b->length) - (a->length < b->length);
}

static ZxValue intl_supported_values(ZxRuntime *r, ZxValue key) {
  UErrorCode error = U_ZERO_ERROR;
  UEnumeration *items = NULL;
  const char *keyword = NULL;
  if (named(key, "calendar")) {
    keyword = "calendar";
    items = ICU(ucal_getKeywordValuesForLocale)(keyword, "root", 0, &error);
  } else if (named(key, "collation")) {
    keyword = "collation";
    items = ICU(ucol_getKeywordValues)(keyword, &error);
  } else if (named(key, "currency")) {
    items = ICU(ucurr_openISOCurrencies)(UCURR_ALL, &error);
  } else if (named(key, "timeZone")) {
    items = ICU(ucal_openTimeZoneIDEnumeration)(UCAL_ZONE_TYPE_CANONICAL_LOCATION, NULL,
                                                NULL, &error);
  } else if (named(key, "numberingSystem")) {
    items = ICU(unumsys_openAvailableNames)(&error);
  } else {
    error = U_ILLEGAL_ARGUMENT_ERROR;
  }
  ZxValue result = zx_array(r, NULL, 0);
  if (items) {
    const char *value;
    while ((value = ICU(uenum_next)(items, NULL, &error))) {
      if (keyword) {
        value = ICU(uloc_toUnicodeLocaleType)(keyword, value);
      }
      if (value && strcmp(value, "standard") && strcmp(value, "search")) {
        intl_add_unique(r, result, zx_utf8(r, value));
      }
    }
    ICU(uenum_close)(items);
  }
  intl_check(r, error);
  if (result.heap->length > 1) {
    qsort(result.heap->items, result.heap->length, sizeof(ZxValue), intl_order);
  }
  return result;
}

static ZxValue intl_static(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  ZxValue method = fn.heap->items[0], arg = n ? args[0] : zx_void();
  if (named(method, "supportedValuesOf")) {
    return intl_supported_values(r, arg);
  }
  if (named(method, "@@hasInstance")) {
    return zx_boolean(proxy_object(arg) &&
                      equal(object_prototype(r, arg), fn.heap->items[1]));
  }
  return intl_locales(r, arg, named(method, "supportedLocalesOf"));
}

static ZxValue intl_construct(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static ZxValue intl_locale_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t n) {
  (void)args;
  (void)n;
  ZxValue name = fn.heap->items[0], tag = fn.heap->items[1];
  if (named(name, "toString")) {
    return tag;
  }
  char id[512], result[512];
  intl_locale_id(r, tag, zx_void(), id);
  UErrorCode error = U_ZERO_ERROR;
  if (named(name, "maximize")) {
    ICU(uloc_addLikelySubtags)(id, result, sizeof result, &error);
  } else {
    ICU(uloc_minimizeSubtags)(id, result, sizeof result, &error);
  }
  intl_check(r, error);
  ZxValue value = intl_tag(r, result);
  return intl_construct(r, fn.heap->items[2], &value, 1);
}

static void intl_locale_fields(ZxRuntime *r, ZxValue obj, ZxValue ctor, const char *id,
                               ZxValue tag) {
  char text[512];
  UErrorCode error = U_ZERO_ERROR;
  ICU(uloc_getBaseName)(id, text, sizeof text, &error);
  intl_check(r, error);
  intl_put(r, obj, "baseName", intl_tag(r, text));
  ICU(uloc_getLanguage)(id, text, sizeof text, &error);
  intl_check(r, error);
  intl_put(r, obj, "language", zx_utf8(r, *text ? text : "und"));
  ICU(uloc_getCountry)(id, text, sizeof text, &error);
  intl_check(r, error);
  if (*text) {
    intl_put(r, obj, "region", zx_utf8(r, text));
  }
  ICU(uloc_getScript)(id, text, sizeof text, &error);
  intl_check(r, error);
  if (*text) {
    intl_put(r, obj, "script", zx_utf8(r, text));
  }
  static const char *const keys[] = {"calendar", "collation",    "numbers",
                                     "hours",    "colcasefirst", "colnumeric"};
  static const char *const fields[] = {"calendar",  "collation", "numberingSystem",
                                       "hourCycle", "caseFirst", "numeric"};
  for (size_t i = 0; i < 6; i++) {
    int length = ICU(uloc_getKeywordValue)(id, keys[i], text, sizeof text, &error);
    intl_check(r, error);
    if (i == 5) {
      intl_put(r, obj, fields[i],
               zx_boolean(length && (!strcmp(text, "yes") || !strcmp(text, "true"))));
    } else if (length) {
      const char *type = ICU(uloc_toUnicodeLocaleType)(keys[i], text);
      if (type) {
        intl_put(r, obj, fields[i], zx_utf8(r, type));
      }
    }
  }
  static const char *const methods[] = {"maximize", "minimize", "toString"};
  for (size_t i = 0; i < 3; i++) {
    ZxValue state[] = {zx_utf8(r, methods[i]), tag, ctor};
    intl_put(r, obj, methods[i], zx_native_closure(r, intl_locale_method, state, 3));
  }
}

static ZxValue intl_containing(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t n) {
  ZxValue input = fn.heap->items[0], granularity = fn.heap->items[1];
  double offset = n ? trunc(zx_builtin_number(r, args, 1).number) : 0;
  if (isnan(offset)) {
    offset = 0;
  }
  if (offset < 0 || offset >= input.heap->length) {
    return zx_void();
  }
  UBreakIteratorType kind = named(granularity, "word")       ? UBRK_WORD
                            : named(granularity, "sentence") ? UBRK_SENTENCE
                                                             : UBRK_CHARACTER;
  UErrorCode error = U_ZERO_ERROR;
  char *locale = zx_to_utf8(r, fn.heap->items[2]);
  UBreakIterator *it =
      ICU(ubrk_open)(kind, locale, input.heap->text, input.heap->length, &error);
  free(locale);
  intl_check(r, error);
  int end = ICU(ubrk_following)(it, (int32_t)offset),
      status = ICU(ubrk_getRuleStatus)(it), start = ICU(ubrk_previous)(it);
  ICU(ubrk_close)(it);
  if (start < 0 || end <= start) {
    return zx_void();
  }
  ZxValue obj = zx_object(r, NULL, NULL, 0);
  intl_put(r, obj, "index", zx_number(start));
  intl_put(r, obj, "input", input);
  intl_put(r, obj, "segment", zx_string(r, input.heap->text + start, end - start));
  if (kind == UBRK_WORD) {
    intl_put(r, obj, "isWordLike", zx_boolean(status >= UBRK_WORD_NONE_LIMIT));
  }
  return obj;
}

#include "intl_format.h"

static ZxValue intl_compare(ZxRuntime *r, const char *locale, ZxValue options,
                            const ZxValue *args, size_t n, UErrorCode *error) {
  ZxValue left = zx_text(r, n ? args[0] : zx_void()),
          right = zx_text(r, n > 1 ? args[1] : zx_void());
  UCollator *collator = ICU(ucol_open)(locale, error);
  if (U_FAILURE(*error)) {
    return zx_void();
  }
  ICU(ucol_setAttribute)(collator, UCOL_NORMALIZATION_MODE, UCOL_ON, error);
  ZxValue numeric = intl_option(r, options, "numeric"),
          sensitivity = intl_option(r, options, "sensitivity"),
          order = intl_option(r, options, "caseFirst");
  if (numeric.type != ZX_VOID) {
    ICU(ucol_setAttribute)(collator, UCOL_NUMERIC_COLLATION,
                           zx_truth(numeric) ? UCOL_ON : UCOL_OFF, error);
  }
  if (order.type != ZX_VOID) {
    ICU(ucol_setAttribute)(collator, UCOL_CASE_FIRST,
                           named(order, "upper")   ? UCOL_UPPER_FIRST
                           : named(order, "lower") ? UCOL_LOWER_FIRST
                                                   : UCOL_OFF,
                           error);
  }
  if (sensitivity.type != ZX_VOID) {
    ICU(ucol_setStrength)(collator, named(sensitivity, "accent")    ? UCOL_SECONDARY
                                    : named(sensitivity, "variant") ? UCOL_TERTIARY
                                                                    : UCOL_PRIMARY);
    if (named(sensitivity, "case")) {
      ICU(ucol_setAttribute)(collator, UCOL_CASE_LEVEL, UCOL_ON, error);
    }
  }
  if (zx_truth(intl_option(r, options, "ignorePunctuation"))) {
    ICU(ucol_setAttribute)(collator, UCOL_ALTERNATE_HANDLING, UCOL_SHIFTED, error);
  }
  int result = ICU(ucol_strcoll)(collator, left.heap->text, left.heap->length,
                                 right.heap->text, right.heap->length);
  ICU(ucol_close)(collator);
  return zx_number(result);
}

static ZxValue intl_display(ZxRuntime *r, const char *locale, ZxValue options,
                            ZxValue input, UErrorCode *error) {
  ZxValue kind = intl_option(r, options, "type");
  ULocaleDisplayNames *names = ICU(uldn_open)(
      locale,
      intl_option_is(r, options, "languageDisplay", "standard") ? ULDN_STANDARD_NAMES
                                                                : ULDN_DIALECT_NAMES,
      error);
  if (U_FAILURE(*error)) {
    return zx_void();
  }
  char *code = zx_to_utf8(r, input);
  UChar text[1024];
  int length = 0;
  if (named(kind, "region")) {
    length = ICU(uldn_regionDisplayName)(names, code, text, 1024, error);
  } else if (named(kind, "script")) {
    length = ICU(uldn_scriptDisplayName)(names, code, text, 1024, error);
  } else if (named(kind, "language")) {
    length = ICU(uldn_localeDisplayName)(names, code, text, 1024, error);
  } else if (named(kind, "calendar") || named(kind, "currency")) {
    length = ICU(uldn_keyValueDisplayName)(
        names, named(kind, "calendar") ? "calendar" : "currency", code, text, 1024,
        error);
  } else {
    *error = U_ILLEGAL_ARGUMENT_ERROR;
  }
  free(code);
  ICU(uldn_close)(names);
  if (U_FAILURE(*error)) {
    return zx_void();
  }
  ZxValue value = zx_string(r, text, length);
  return equal(input, value) && intl_option_is(r, options, "fallback", "none")
             ? zx_void()
             : value;
}

static ZxValue intl_method(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  ZxValue family = fn.heap->items[0], method = fn.heap->items[1],
          tag = fn.heap->items[2], options = fn.heap->items[3];
  ZxValue input = n ? args[0] : zx_void(), out = zx_void();
  if (named(method, "resolvedOptions")) {
    out = zx_object(r, NULL, NULL, 0);
    for (size_t i = 0; i < options.heap->length; i++) {
      put_field(r, out, options.heap->keys[i], options.heap->items[i]);
    }
    intl_put(r, out, "locale", tag);
    return out;
  }
  if (named(method, "segment")) {
    ZxValue state[] = {zx_text(r, input), intl_option(r, options, "granularity"), tag};
    out = zx_object(r, NULL, NULL, 0);
    intl_put(r, out, "containing", zx_native_closure(r, intl_containing, state, 3));
    return out;
  }
  int parts = named(method, "formatToParts") || named(method, "formatRangeToParts");
  int range = named(method, "formatRange") || named(method, "formatRangeToParts");
  UErrorCode error = U_ZERO_ERROR;
  char locale[512];
  intl_locale_id(r, tag, zx_void(), locale);
  if (named(family, "Collator")) {
    out = intl_compare(r, locale, options, args, n, &error);
  } else if (named(family, "DisplayNames")) {
    out = intl_display(r, locale, options, input, &error);
  } else if (named(family, "NumberFormat")) {
    out = intl_number(r, locale, options, args, n, parts, range, &error);
  } else if (named(family, "DateTimeFormat")) {
    out = intl_date(r, locale, options, args, n, parts, range, &error);
  } else if (named(family, "ListFormat")) {
    out = intl_list(r, locale, options, input, parts, &error);
  } else if (named(family, "RelativeTimeFormat")) {
    out = intl_relative(r, locale, options, args, n, parts, &error);
  } else if (named(family, "PluralRules")) {
    UPluralRules *rules = ICU(uplrules_openForType)(
        locale,
        intl_option_is(r, options, "type", "ordinal") ? UPLURAL_TYPE_ORDINAL
                                                      : UPLURAL_TYPE_CARDINAL,
        &error);
    UChar text[32];
    int len = U_SUCCESS(error)
                  ? ICU(uplrules_select)(rules, zx_builtin_number(r, &input, 1).number,
                                         text, 32, &error)
                  : 0;
    ICU(uplrules_close)(rules);
    if (U_SUCCESS(error)) {
      out = zx_string(r, text, len);
    }
  }
  intl_check(r, error);
  return out;
}

static ZxValue intl_construct(ZxRuntime *r, ZxValue ctor, const ZxValue *args,
                              size_t n) {
  ZxValue family = ctor.heap->items[0], input = n ? args[0] : zx_void();
  ZxValue options = zx_object(r, NULL, NULL, 0), object = zx_object(r, NULL, NULL, 0);
  object_info(r, object)->prototype = ctor.heap->items[1];
  if (n > 1 && args[1].type == ZX_OBJECT) {
    for (size_t i = 0; i < args[1].heap->length; i++) {
      ZxValue key = args[1].heap->keys[i];
      put_field(r, options, key, zx_get(r, args[1], key));
    }
  }
  if (named(family, "Locale")) {
    char id[512];
    intl_locale_id(r, input, options, id);
    intl_locale_fields(r, object, ctor, id, intl_tag(r, id));
    return object;
  }
  ZxValue locales = intl_locales(r, input, 1);
  ZxValue tag = locales.heap->length ? locales.heap->items[0]
                                     : intl_tag(r, ICU(uloc_getDefault)());
  const char *methods[5] = {"resolvedOptions", NULL, NULL, NULL, NULL};
  if (named(family, "Collator")) {
    methods[1] = "compare";
  } else if (named(family, "DisplayNames")) {
    methods[1] = "of";
  } else if (named(family, "PluralRules")) {
    methods[1] = "select";
  } else if (named(family, "Segmenter")) {
    methods[1] = "segment";
  } else if (named(family, "DurationFormat")) {
    property_error(r, "Intl.DurationFormat is unavailable in this ICU binding");
  } else {
    methods[1] = "format";
    methods[2] = "formatToParts";
    if (named(family, "DateTimeFormat") || named(family, "NumberFormat")) {
      methods[3] = "formatRange";
      methods[4] = "formatRangeToParts";
    }
  }
  for (size_t i = 0; i < 5 && methods[i]; i++) {
    ZxValue state[] = {family, zx_utf8(r, methods[i]), tag, options};
    intl_put(r, object, methods[i], zx_native_closure(r, intl_method, state, 4));
  }
  return object;
}

static ZxValue intl_namespace(ZxRuntime *r) {
  if (r->intl.type != ZX_VOID) {
    return r->intl;
  }
  r->intl = zx_object(r, NULL, NULL, 0);
  const char *const families[] = {
      "Collator", "DateTimeFormat", "DisplayNames", "DurationFormat",     "ListFormat",
      "Locale",   "NumberFormat",   "PluralRules",  "RelativeTimeFormat", "Segmenter"};
  for (size_t i = 0; i < sizeof families / sizeof *families; i++) {
    char name[64];
    snprintf(name, sizeof name, "Intl.%s", families[i]);
    ZxValue proto = intrinsic_prototype(r, zx_utf8(r, name)),
            fields = zx_object(r, NULL, NULL, 0);
    intl_put(r, fields, "prototype", proto);
    ZxValue method[] = {zx_utf8(r, "@@hasInstance"), proto};
    intl_put(r, fields, "@@hasInstance", zx_native_closure(r, intl_static, method, 2));
    if (strcmp(families[i], "Locale")) {
      method[0] = zx_utf8(r, "supportedLocalesOf");
      intl_put(r, fields, "supportedLocalesOf",
               zx_native_closure(r, intl_static, method, 1));
    }
    ZxValue state[] = {zx_utf8(r, families[i]), proto, fields};
    ZxValue ctor = zx_native_closure(r, intl_construct, state, 3);
    ctor.heap->function_properties = ctor.heap->items + 2;
    intl_put(r, r->intl, families[i], ctor);
  }
  const char *const globals[] = {"getCanonicalLocales", "supportedValuesOf"};
  for (int i = 0; i < 2; i++) {
    ZxValue name = zx_utf8(r, globals[i]);
    intl_put(r, r->intl, globals[i], zx_native_closure(r, intl_static, &name, 1));
  }
  return r->intl;
}

static ZxValue intl_string(ZxRuntime *r, ZxValue input, ZxValue name,
                           const ZxValue *args, size_t n) {
  UErrorCode error = U_ZERO_ERROR;
  if (named(name, "localeCompare")) {
    ZxValue locales = intl_locales(r, n > 1 ? args[1] : zx_void(), 1);
    char locale[512];
    if (locales.heap->length) {
      intl_locale_id(r, locales.heap->items[0], zx_void(), locale);
    }
    ZxValue pair[] = {input, n ? args[0] : zx_void()};
    ZxValue result =
        intl_compare(r, locales.heap->length ? locale : ICU(uloc_getDefault)(),
                     n > 2 ? args[2] : zx_void(), pair, 2, &error);
    intl_check(r, error);
    return result;
  }
  ZxValue form = n && args[0].type != ZX_VOID ? zx_text(r, args[0]) : zx_void();
  const UNormalizer2 *normalizer =
      form.type == ZX_VOID || named(form, "NFC") ? ICU(unorm2_getNFCInstance)(&error)
      : named(form, "NFD")                       ? ICU(unorm2_getNFDInstance)(&error)
      : named(form, "NFKC")                      ? ICU(unorm2_getNFKCInstance)(&error)
      : named(form, "NFKD")                      ? ICU(unorm2_getNFKDInstance)(&error)
                                                 : NULL;
  if (!normalizer) {
    ZxValue msg = zx_utf8(r, "invalid normalization form");
    zx_throw(r, error_new(r, ZX_BUILTIN_RANGE_ERROR, &msg, 1));
  }
  int32_t len = ICU(unorm2_normalize)(normalizer, input.heap->text, input.heap->length,
                                      NULL, 0, &error);
  if (error == U_BUFFER_OVERFLOW_ERROR) {
    error = U_ZERO_ERROR;
  }
  intl_check(r, error);
  ZxValue result = allocate_heap(r, ZX_STRING, len, true);
  ICU(unorm2_normalize)(normalizer, input.heap->text, input.heap->length,
                        result.heap->text, len, &error);
  intl_check(r, error);
  return result;
}

/* PCRE2 accepts short Unicode categories. Resolve exact Unicode aliases
 * through ICU, including aggregate categories such as Letter and Mark. */
static inline const char *intl_category(const char *name) {
  const char *key = name;
  if (!strncmp(key, "General_Category=", 17)) {
    key += 17;
  } else if (!strncmp(key, "gc=", 3)) {
    key += 3;
  }
  int32_t mask = ICU(u_getPropertyValueEnum)(UCHAR_GENERAL_CATEGORY_MASK, key);
  if (mask == UCHAR_INVALID_CODE) {
    return NULL;
  }
  const char *short_name = ICU(u_getPropertyValueName)(UCHAR_GENERAL_CATEGORY_MASK,
                                                       mask, U_SHORT_PROPERTY_NAME);
  const char *long_name = ICU(u_getPropertyValueName)(UCHAR_GENERAL_CATEGORY_MASK, mask,
                                                      U_LONG_PROPERTY_NAME);
  return (short_name &&
          (!strcmp(short_name, key) || (long_name && !strcmp(long_name, key))))
             ? short_name
             : NULL;
}

#define ZX_INTL_CATEGORY 1
#undef ICU
#undef INTL_STRINGIFY
#undef INTL_STRINGIFY_
#else
static ZxValue intl_string(ZxRuntime *r, ZxValue input, ZxValue name,
                           const ZxValue *args, size_t n) {
  (void)input;
  (void)name;
  (void)args;
  (void)n;
  property_error(
      r, "native Unicode normalization and collation require ICU 74 or later on Linux");
  return zx_void();
}

static ZxValue intl_namespace(ZxRuntime *r) {
  property_error(r, "native Intl requires ICU 74 or later on Linux");
  return zx_void();
}
#endif
