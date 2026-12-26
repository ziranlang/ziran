#ifndef ZIRAN_DOCUMENTS_ODF_H
#define ZIRAN_DOCUMENTS_ODF_H

#include <stdbool.h>
#include <stddef.h>

typedef enum { ODF_TEXT, ODF_PRESENTATION } OdfKind;

typedef enum { ODF_PARAGRAPH, ODF_HEADING, ODF_SLIDE } OdfBlockKind;

typedef struct {
  OdfBlockKind kind;
  unsigned level; /* Outline level for headings, list depth for paragraphs. */
  char *text;     /* UTF-8, slide name for slide boundaries. */
} OdfBlock;

typedef struct {
  OdfBlock *blocks;
  size_t count;
  struct OdfStyles *styles;
} OdfDocument;

/* Read a packaged document into an empty output. On failure no partial text remains. */
#if defined(__GNUC__)
#pragma GCC visibility push(default)
#endif
bool odf_read(OdfDocument *out, OdfKind kind, const unsigned char *bytes,
              size_t length);
/* Resolve a property through the named style, its parents, then family defaults.
 * Use the ODF family, local property group (e.g. "text-properties") and canonical
 * qualified property (e.g. "fo:font-size"). The returned string lives with the
 * document. */
const char *odf_style_property(const OdfDocument *document, const char *family,
                               const char *name, const char *group, const char *key);
void odf_free(OdfDocument *document);
#if defined(__GNUC__)
#pragma GCC visibility pop
#endif

#endif
