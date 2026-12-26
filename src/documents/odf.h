#ifndef ZIRAN_DOCUMENTS_ODF_H
#define ZIRAN_DOCUMENTS_ODF_H

#include <stdbool.h>
#include <stddef.h>

/* ODF_SPREADSHEET is for package placement checks only. The workbook module
 * owns cell evaluation and spreadsheet display. */
typedef enum { ODF_TEXT, ODF_PRESENTATION, ODF_SPREADSHEET } OdfKind;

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

/* The first placement problem, using canonical ODF names with static lifetime.
 * A NULL name denotes a name outside the ODF 1.2 vocabulary. */
typedef struct {
  const char *parent;
  const char *member;
  bool attribute;
} OdfPlacement;

/* Read a packaged document into an empty output. On failure no partial text remains. */
#if defined(__GNUC__)
#pragma GCC visibility push(default)
#endif
bool odf_read(OdfDocument *out, OdfKind kind, const unsigned char *bytes,
              size_t length);
/* Also check direct element and attribute placement in content.xml and styles.xml.
 * This optional check does not enforce value types, order, or cardinality.
 * Normal viewing still accepts documents with application-specific extensions. */
bool odf_read_checked(OdfDocument *out, OdfKind kind, const unsigned char *bytes,
                      size_t length, OdfPlacement *issue);
/* Resolve a property through the named style, its parents, then family defaults.
 * Use the ODF family, local property group (e.g. "text-properties") and canonical
 * qualified property (e.g. "fo:font-size"). The returned string lives with the
 * document. */
const char *odf_style_property(const OdfDocument *document, const char *family,
                               const char *name, const char *group, const char *key);
/* Screen an XML fragment against a named ODF 1.2 production. The outer
 * element supplies its attributes and content. This bounded import check
 * uses greedy matching, schema order for interleaves and lexical screening,
 * not complete Relax NG validation or cross-reference resolution. */
bool odf_check_fragment(bool manifest, const char *production, const void *bytes,
                        size_t length);
void odf_free(OdfDocument *document);
#if defined(__GNUC__)
#pragma GCC visibility pop
#endif

#endif
