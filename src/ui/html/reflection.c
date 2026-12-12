#include "internal.h"
#include <ctype.h>
#include <stdlib.h>
#include <strings.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* These getters reflect the immutable parsed tree before layout. */
typedef struct {
  const char *elements;
  const char *property;
  const char *attribute;
} Reflection;

static const Reflection strings[] = {
    {"*", "id", NULL},
    {"*", "nonce", NULL},
    {"*", "htmlCustomElementRegistry", "customelementregistry"},
    {"template", "htmlFor", "for"},
    {"template", "shadowRootCustomElementRegistry", NULL},
    {"*", "className", "class"},
    {"*", "accessKey", NULL},
    {"*", "lang", NULL},
    {"*", "slot", NULL},
    {"*", "title", NULL},
    {"a area", "download", NULL},
    {"a area", "ping", NULL},
    {"a link", "hreflang", NULL},
    {"a area link", "rel", NULL},
    {"a area base form", "target", NULL},
    {"a embed link object ol script source", "type", NULL},
    {"area img input", "alt", NULL},
    {"area", "coords", NULL},
    {"area", "shape", NULL},
    {"button input", "formTarget", NULL},
    {"button details fieldset form iframe input map "
     "meta object output select slot textarea",
     "name", NULL},
    {"button data", "value", NULL},
    {"del ins time", "dateTime", NULL},
    {"embed iframe object", "height", NULL},
    {"embed iframe object", "width", NULL},
    {"form", "acceptCharset", "accept-charset"},
    {"iframe", "allow", NULL},
    {"iframe", "srcdoc", NULL},
    {"img source", "sizes", NULL},
    {"img source", "srcset", NULL},
    {"img", "useMap", NULL},
    {"input", "accept", NULL},
    {"input textarea", "dirName", NULL},
    {"input", "defaultValue", "value"},
    {"input", "max", NULL},
    {"input", "min", NULL},
    {"input", "pattern", NULL},
    {"input textarea", "placeholder", NULL},
    {"input", "step", NULL},
    {"label", "htmlFor", "for"},
    {"link", "imageSizes", NULL},
    {"link", "imageSrcset", NULL},
    {"link script", "integrity", NULL},
    {"link meta source style", "media", NULL},
    {"meta", "content", NULL},
    {"meta", "httpEquiv", "http-equiv"},
    {"optgroup track", "label", NULL},
    {"td th", "headers", NULL},
    {"textarea", "wrap", NULL},
    {"th", "abbr", NULL},
    {"track", "srclang", NULL}};

static const Reflection booleans[] = {
    {"*", "autofocus", NULL},
    {"*", "inert", NULL},
    {"*", "headingReset", NULL},
    {"input", "alpha", NULL},
    {"input", "switch", NULL},
    {"img", "controls", NULL},
    {"link", "disabled", NULL},
    {"audio video", "autoplay", NULL},
    {"audio video", "controls", NULL},
    {"audio video", "loop", NULL},
    {"audio video", "defaultMuted", "muted"},
    {"button fieldset input optgroup option select textarea", "disabled", NULL},
    {"button input", "formNoValidate", NULL},
    {"details dialog", "open", NULL},
    {"form", "noValidate", NULL},
    {"iframe", "allowFullscreen", NULL},
    {"img", "isMap", NULL},
    {"input", "defaultChecked", "checked"},
    {"input select", "multiple", NULL},
    {"input textarea", "readOnly", NULL},
    {"input select textarea", "required", NULL},
    {"ol", "reversed", NULL},
    {"option", "defaultSelected", "selected"},
    {"script", "async", NULL},
    {"script", "defer", NULL},
    {"script", "noModule", NULL},
    {"template", "shadowRootClonable", NULL},
    {"template", "shadowRootDelegatesFocus", NULL},
    {"template", "shadowRootSerializable", NULL},
    {"track", "default", NULL},
    {"video", "playsInline", NULL}};

static int applies(const char *elements, const char *tag) {
  if (*elements == '*') {
    return 1;
  }
  size_t length = strlen(tag);
  while (*elements) {
    size_t word = strcspn(elements, " ");
    if (word == length && !memcmp(elements, tag, word)) {
      return 1;
    }
    elements += word;
    if (*elements) {
      elements++;
    }
  }
  return 0;
}

#include "reflected_strings.h"

/* Return an independently owned URL, sharing the parser's canonicalization
 * with the live DOM. Reject malformed network addresses. */
char *html_url_normalize(const char *text) {
  if (!isalpha((unsigned char)*text)) {
    return NULL;
  }
  const char *p = text + 1;
  while (isalnum((unsigned char)*p) || *p == '+' || *p == '-' || *p == '.') {
    ++p;
  }
  if (*p != ':') {
    return NULL;
  }
  if (strncasecmp(text, "http:", 5) && strncasecmp(text, "https:", 6) &&
      strncasecmp(text, "ws:", 3) && strncasecmp(text, "wss:", 4) &&
      strncasecmp(text, "ftp:", 4)) {
    char *copy = malloc(strlen(text) + 1);
    if (copy) {
      strcpy(copy, text);
      for (char *q = copy; *q != ':'; q++) {
        *q = html_ascii_lower(*q);
      }
    }
    return copy;
  }
  HtmlDocument *storage = calloc(1, sizeof *storage);
  if (!storage) {
    return NULL;
  }
  HtmlParser parser = {.document = storage};
  if (setjmp(parser.allocation_failure)) {
    html_document_free(storage);
    return NULL;
  }
  const char *address = network_url(&parser, text);
  char *copy = address == text ? NULL : malloc(strlen(address) + 1);
  if (copy) {
    strcpy(copy, address);
  }
  html_document_free(storage);
  return copy;
}

static HtmlProperty text(const char *value) {
  return (HtmlProperty){.type = value ? HTML_PROPERTY_STRING : HTML_PROPERTY_NULL,
                        .text = value};
}

static HtmlProperty boolean(int value) {
  return (HtmlProperty){.type = HTML_PROPERTY_BOOLEAN, .number = value != 0};
}

typedef struct {
  const char *elements;
  const char *property;
  long minimum;
  long maximum;
  long missing;
  int clamp;
} IntegerRule;

static const IntegerRule integers[] = {
    {"*", "headingOffset", 0, 8, 0, 1},
    {"canvas", "width", 0, INT32_MAX, 300, 0},
    {"canvas", "height", 0, INT32_MAX, 150, 0},
    {"video source img input", "width", 0, INT32_MAX, 0, 0},
    {"video source img input", "height", 0, INT32_MAX, 0, 0},
    {"col colgroup", "span", 1, 1000, 1, 1},
    {"td th", "colSpan", 1, 1000, 1, 1},
    {"td th", "rowSpan", 0, 65534, 1, 1},
    {"input textarea", "maxLength", 0, INT32_MAX, -1, 0},
    {"input textarea", "minLength", 0, INT32_MAX, -1, 0},
    {"input", "size", 1, INT32_MAX, 20, 0},
    {"li", "value", INT32_MIN, INT32_MAX, 0, 0},
    {"ol", "start", INT32_MIN, INT32_MAX, 1, 0},
    {"select", "size", 0, INT32_MAX, 0, 0},
    {"textarea", "cols", 1, INT32_MAX, 20, 0},
    {"textarea", "rows", 1, INT32_MAX, 2, 0}};

/* HTML integer parsing consumes the first decimal run. Accumulate at most
   one beyond the signed IDL range, so even arbitrarily long input can be
   distinguished from a parse error when the getter clamps the result. */
static long integer(const IntegerRule *rule, const char *value) {
  if (!value) {
    return rule->missing;
  }
  while (html_space(*value)) {
    ++value;
  }
  int negative = *value == '-';
  if (negative || *value == '+') {
    ++value;
  }
  if (*value < '0' || *value > '9') {
    return rule->missing;
  }
  int64_t magnitude = 0;
  while (*value >= '0' && *value <= '9') {
    magnitude = magnitude * 10 + (*value++ - '0');
    if (magnitude > (int64_t)INT32_MAX + 1) {
      magnitude = (int64_t)INT32_MAX + 2;
      break;
    }
  }
  if (negative && magnitude && rule->minimum >= 0) {
    return rule->missing;
  }
  int64_t result = negative ? -magnitude : magnitude;
  if (result < rule->minimum) {
    return rule->clamp ? rule->minimum : rule->missing;
  }
  if (result > rule->maximum) {
    return rule->clamp ? rule->maximum : rule->missing;
  }
  return (long)result;
}

typedef struct {
  const char *elements;
  const char *property;
  const char *missing;
  const char *invalid;
  const char *empty;
  const char *keywords[24];
} KeywordRule;

static const KeywordRule keywords[] = {
    {"audio video", "preload", "", "", "auto", {"none", "metadata", "auto"}},
    {"template",
     "shadowRootSlotAssignment",
     "named",
     "named",
     NULL,
     {"manual", "named"}},
    {"link", "as", "", "", NULL, {"audio",         "audioworklet", "document",
                                  "embed",         "fetch",        "font",
                                  "frame",         "iframe",       "image",
                                  "json",          "manifest",     "object",
                                  "paintworklet",  "report",       "script",
                                  "serviceworker", "sharedworker", "style",
                                  "track",         "video",        "worker",
                                  "xslt"}},
    {"input",
     "colorSpace",
     "limited-srgb",
     "limited-srgb",
     NULL,
     {"limited-srgb", "display-p3"}},
    /* A dialog in a newly parsed document is never modal. */
    {"dialog", "closedBy", "none", "none", NULL, {"none", "any", "closerequest"}},
    {"*", "dir", "", "", NULL, {"ltr", "rtl", "auto"}},
    {"*",
     "contentEditable",
     "inherit",
     "inherit",
     "true",
     {"true", "false", "plaintext-only"}},
    {"*",
     "enterKeyHint",
     "",
     "",
     NULL,
     {"enter", "done", "go", "next", "previous", "search", "send"}},
    {"*",
     "inputMode",
     "",
     "",
     NULL,
     {"none", "text", "tel", "url", "email", "numeric", "decimal", "search"}},
    {"*", "popover", NULL, "manual", "auto", {"auto", "manual", "hint"}},
    {"a area iframe img link script",
     "referrerPolicy",
     "",
     "",
     NULL,
     {"no-referrer", "no-referrer-when-downgrade", "same-origin", "origin",
      "strict-origin", "origin-when-cross-origin", "strict-origin-when-cross-origin",
      "unsafe-url"}},
    {"audio img link script video",
     "crossOrigin",
     NULL,
     "anonymous",
     "anonymous",
     {"anonymous", "use-credentials"}},
    {"audio iframe img video", "loading", "eager", "eager", NULL, {"eager", "lazy"}},
    {"button input", "formMethod", "", "get", NULL, {"get", "post", "dialog"}},
    {"button input",
     "formEnctype",
     "",
     "application/x-www-form-urlencoded",
     NULL,
     {"application/x-www-form-urlencoded", "multipart/form-data", "text/plain"}},
    {"button input",
     "popoverTargetAction",
     "toggle",
     "toggle",
     NULL,
     {"hide", "show", "toggle"}},
    {"form", "method", "get", "get", NULL, {"get", "post", "dialog"}},
    {"form",
     "enctype",
     "application/x-www-form-urlencoded",
     "application/x-www-form-urlencoded",
     NULL,
     {"application/x-www-form-urlencoded", "multipart/form-data", "text/plain"}},
    {"form", "autocomplete", "on", "on", NULL, {"on", "off"}},
    {"img", "decoding", "auto", "auto", NULL, {"async", "sync", "auto"}},
    {"img link script", "fetchPriority", "auto", "auto", NULL, {"high", "low", "auto"}},
    {"template", "shadowRootMode", "", "", NULL, {"open", "closed"}},
    {"th", "scope", "", "", NULL, {"row", "col", "rowgroup", "colgroup"}},
    {"track",
     "kind",
     "subtitles",
     "metadata",
     NULL,
     {"subtitles", "captions", "descriptions", "chapters", "metadata"}}};

static HtmlProperty keyword(const KeywordRule *rule, const char *value) {
  if (!value) {
    return text(rule->missing);
  }
  if (!*value && rule->empty) {
    return text(rule->empty);
  }
  for (size_t i = 0; rule->keywords[i]; ++i) {
    if (html_ascii_equal(rule->keywords[i], value)) {
      return text(rule->keywords[i]);
    }
  }
  return text(rule->invalid);
}

static const Reflection *lookup(const Reflection *names, size_t count,
                                const HtmlNode *node, const char *property) {
  for (size_t i = 0; i < count; i++) {
    if (!strcmp(names[i].property, property) &&
        applies(names[i].elements, node->name)) {
      return &names[i];
    }
  }
  return NULL;
}

const char *html_reflection_attribute(const HtmlNode *node, const char *property,
                                      int *boolean) {
  if (!node || node->type != HTML_ELEMENT || node->ns != HTML_NS_HTML) {
    return NULL;
  }
  const Reflection *item =
      lookup(booleans, sizeof booleans / sizeof *booleans, node, property);
  *boolean = item != NULL;
  if (!item) {
    item = lookup(strings, sizeof strings / sizeof *strings, node, property);
  }
  if (!item) {
    item = lookup(urls, sizeof urls / sizeof *urls, node, property);
  }
  if (!item) {
    return NULL;
  }
  return item->attribute ? item->attribute : item->property;
}

static long default_tab_index(const HtmlNode *node) {
  if (applies("a area button frame iframe input object select textarea", node->name)) {
    return 0;
  }
  if (!strcmp(node->name, "summary") && node->parent &&
      node->parent->type == HTML_ELEMENT && !strcmp(node->parent->name, "details")) {
    for (const HtmlNode *child = node->parent->first_child; child;
         child = child->next_sibling) {
      if (child->type == HTML_ELEMENT && !strcmp(child->name, "summary")) {
        return child == node ? 0 : -1;
      }
    }
  }
  return -1;
}

HtmlProperty html_reflected_property(const HtmlNode *node, const char *property) {
  HtmlProperty unknown = {.type = HTML_PROPERTY_UNKNOWN};
  if (!node || node->type != HTML_ELEMENT || !node->name || !property) {
    return unknown;
  }
  const Reflection *item =
      lookup(strings, sizeof strings / sizeof *strings, node, property);
  if (item) {
    const char *value =
        html_element_attribute(node, item->attribute ? item->attribute : property);
    return text(value ? value : "");
  }
  item = lookup(booleans, sizeof booleans / sizeof *booleans, node, property);
  if (item) {
    return boolean(html_element_attribute(node, item->attribute ? item->attribute
                                                                : property) != NULL);
  }
  const char *value = html_element_attribute(node, property);
  if (lookup(urls, sizeof urls / sizeof *urls, node, property) ||
      (!strcmp(property, "autocomplete") &&
       applies("input select textarea", node->name))) {
    for (const HtmlAttribute *a = node->attributes; a; a = a->next) {
      if (html_ascii_equal(property, a->name)) {
        return text(a->reflected ? a->reflected : a->value);
      }
    }
    return text("");
  }
  if (!strcmp(property, "value") && !strcmp(node->name, "option")) {
    return text(value ? value : node->option_text ? node->option_text : "");
  }
  if (!strcmp(property, "autocapitalize")) {
    if (!value || !*value) {
      return text("");
    }
    if (html_ascii_equal(value, "none") || html_ascii_equal(value, "off")) {
      return text("none");
    }
    if (html_ascii_equal(value, "words")) {
      return text("words");
    }
    if (html_ascii_equal(value, "characters")) {
      return text("characters");
    }
    return text("sentences");
  }
  if (!strcmp(property, "autocorrect") || !strcmp(property, "spellcheck") ||
      !strcmp(property, "writingSuggestions")) {
    int spelling = !strcmp(property, "spellcheck");
    int suggestions = !strcmp(property, "writingSuggestions");
    for (const HtmlNode *parent = node; parent; parent = parent->parent) {
      const char *setting = html_element_attribute(parent, property);
      if (!setting) {
        continue;
      }
      if (html_ascii_equal(setting, spelling || suggestions ? "false" : "off")) {
        return suggestions ? text("false") : boolean(0);
      }
      if (!*setting ||
          html_ascii_equal(setting, spelling || suggestions ? "true" : "on")) {
        break;
      }
    }
    return suggestions ? text("true") : boolean(1);
  }
  if (!strcmp(node->name, "input") &&
      (!strcmp(property, "width") || !strcmp(property, "height"))) {
    const char *type = html_element_attribute(node, "type");
    if (!type || !html_ascii_equal(type, "image")) {
      return (HtmlProperty){.type = HTML_PROPERTY_INTEGER};
    }
  }
  for (size_t i = 0; i < sizeof integers / sizeof *integers; ++i) {
    const IntegerRule *rule = integers + i;
    if (!strcmp(property, rule->property) && applies(rule->elements, node->name)) {
      return (HtmlProperty){.type = HTML_PROPERTY_INTEGER,
                            .number = integer(rule, value)};
    }
  }
  for (size_t i = 0; i < sizeof keywords / sizeof *keywords; ++i) {
    const KeywordRule *rule = keywords + i;
    if (!strcmp(property, rule->property) && applies(rule->elements, node->name)) {
      return keyword(rule, value);
    }
  }
  if (!strcmp(property, "tabIndex")) {
    IntegerRule rule = {
        .minimum = INT32_MIN, .maximum = INT32_MAX, .missing = default_tab_index(node)};
    return (HtmlProperty){.type = HTML_PROPERTY_INTEGER,
                          .number = integer(&rule, value)};
  }
  if (!strcmp(property, "hidden")) {
    if (value && html_ascii_equal(value, "until-found")) {
      return text("until-found");
    }
    return boolean(value != NULL);
  }
  if (!strcmp(property, "translate")) {
    for (const HtmlNode *parent = node; parent; parent = parent->parent) {
      const char *mode = html_element_attribute(parent, "translate");
      if (mode &&
          (!*mode || html_ascii_equal(mode, "yes") || html_ascii_equal(mode, "no"))) {
        return boolean(!html_ascii_equal(mode, "no"));
      }
    }
    return boolean(1);
  }
  if (!strcmp(property, "draggable")) {
    if (value &&
        (html_ascii_equal(value, "true") || html_ascii_equal(value, "false"))) {
      return boolean(html_ascii_equal(value, "true"));
    }
    return boolean(!strcmp(node->name, "img") ||
                   (!strcmp(node->name, "a") && html_element_attribute(node, "href")));
  }
  return unknown;
}
