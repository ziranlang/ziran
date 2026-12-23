#ifndef ZIRAN_CSS_H
#define ZIRAN_CSS_H

#include <stddef.h>
#include "bundle_format.h"

typedef struct {
  const char *name, *value;
} CssAttribute;

typedef struct CssNode {
  const char *tag;
  const char *id;
  const char *classes;
  const struct CssNode *parent;
  unsigned state;
  const char *inline_style;
  /* Pseudo style request; other fields, including computed, describe its origin. */
  const char *pseudo_element;
  const Style *computed;
  const CssAttribute *attributes;
  size_t attribute_count;
  /* Element position among siblings for structural pseudo-classes. The
   * index is known while the tree builds; the count is filled afterwards. */
  int child_index;
  int child_count;
  int child_elements;
  int type_index, type_count;
  const struct CssNode *previous_sibling, *next_sibling, *first_child;
  const char *text;
  /* Whether the text of an element with dir="auto" runs from right to left. */
  unsigned char text_rtl;
  /* The font size that this kind of element has without a style, or 0. */
  float font_size;
} CssNode;

enum {
  CSS_HOVER = 1,
  CSS_ACTIVE = 2,
  CSS_FOCUS = 4,
  CSS_FOCUS_VISIBLE = 8,
  CSS_DISABLED = 16,
  CSS_ENABLED = 32,
  CSS_CHECKED = 64,
  CSS_FOCUS_WITHIN = 128,
  CSS_INDETERMINATE = 256,
  CSS_LISTED = 512, /* a list box, or an option or group in one */
  CSS_MARKED = 1024 /* the option of a list box that keys start from */
};

/* The caller owns the resolved resource and canonical path through css_reset. */
typedef struct {
  const char *path, *mime;
  const unsigned char *bytes;
  size_t length;
  int index;
} CssResource;

typedef int (*CssResolve)(const char *base, const char *url, CssResource *);
typedef void (*CssFontFace)(const char *family, const CssResource *);
void css_resources(CssResolve resolve, CssFontFace font);
int css_width_pixels(const struct CssWidth *, int available);
void css_add_file(const char *path);
void css_add_text(const char *text);
void css_add_scoped_text(const char *text, const char *scope);
void css_document_text(const char *text);
/* Makes the document a page, whose elements look as in a browser. Without it they are
 * parts of a window and look as elements.h says. The only other difference is that the
 * margins of blocks in a page join: see layout_flow. */
void css_page(void);
int css_is_page(void);
/* Whether the text of an element decides its direction. */
int css_direction_auto(const CssNode *);
/* The side of the lines of a box: 0 left, 1 center, 2 right. */
int css_text_align(const Style *);
/* The direction of the paragraphs in an element: BIDI_LTR, BIDI_RTL or BIDI_AUTO. */
int css_text_base(const Style *);
void css_reset(void);
/* Override a media feature with its CSS value. NULL restores the default. */
int css_media_feature(const char *name, const char *value);
void css_viewport(int width, int height);
void css_compute(const CssNode *node, Style *style);
void css_cache_tree(int active);
/* Reads one transform list into STYLE. Fails without changing it. */
int css_transform_read(Style *style, const char *text);
unsigned css_ancestor_states(void);
unsigned long css_revision(void);
/* Styles answered from the cache since the process started. */
unsigned long css_cache_hits(void);
int css_state_affects_descendants(const CssNode *, unsigned changed);
void css_apply_inline(const char *text, Style *style);
void css_font_family(Style *style, const char *value);

#endif
