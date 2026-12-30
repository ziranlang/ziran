#ifndef ZIRAN_CSS_INTERNAL_H
#define ZIRAN_CSS_INTERNAL_H
#include "../../numeric_text.h"
#include "css.h"
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned int u32;

#define CSS_MAX_VARS 256
#define CSS_MAX_FILE (64 * 1024)
#define CSS_MAX_SELECTOR 512
#define CSS_MAX_DECLS 4096
#define CSS_MAX_MATCH 512
#define CSS_MAX_COMPOUND 32
#define CSS_MAX_POOL (256 * 1024)

typedef struct {
  char text[256];
  int child;
  unsigned states;
  unsigned nested_states;
} Compound;

typedef struct {
  char name[64], value[512];
  int important;
} CssDeclaration;

/* A parsed declaration keeps the specified tokens. Variables, relative units
 * and inheritance still resolve against each element during the cascade. */
typedef struct CssProperty {
  struct CssProperty *next;
  const char *value;
  int important;
  char name[];
} CssProperty;

static inline char *trim(char *s) {
  char *e;

  while (isspace((unsigned char)*s)) {
    s++;
  }
  e = s + strlen(s);
  while (e > s && isspace((unsigned char)e[-1])) {
    e--;
  }
  *e = 0;
  return s;
}

#define CSS_FILTER_PARTS 16

typedef struct {
  uint32_t tag, id;
  uint64_t classes;
  unsigned char has_tag, has_id;
  signed char pseudo;
} CssFilterPart;

typedef struct {
  int count;
  CssFilterPart parts[CSS_FILTER_PARTS];
} CssFilter;

typedef struct {
  uint32_t tag, id;
  uint64_t classes;
  unsigned char has_tag, has_id, pseudo;
} CssNodeFilter;

/* Which tags, ids and classes occur in a set of elements. Two names may share a
 * bit, so a set bit only means that the name can occur. */
#define CSS_NAME_BITS 8192

typedef struct {
  uint64_t bits[CSS_NAME_BITS / 64];
} CssNames;

/* Shared by the candidate rules for one element. */
typedef struct {
  const CssNode *pending;
  CssNames names;
} CssAncestors;

unsigned css_pseudo(const char *, size_t);
int css_functional_pseudo(const char *, size_t);
int css_match(const char *, const CssNode *, int *);
int css_match_scoped(const char *, const CssNode *, const CssNode *, int *);
typedef struct CssSelector CssSelector;
CssSelector *css_selector_compile(const char *, CssFilter *);
void css_selector_free(CssSelector *);
void css_selector_observations_clear(void);
unsigned css_cache_state(const CssNode *);
size_t css_sibling_limit(const CssNode *);
unsigned char css_cache_position(const CssNode *);
int css_indexed_positions(void);
int css_selector_observes_id(const char *);
int css_selector_observes_attribute(const char *);
int css_selector_match(const CssSelector *, const CssNode *, const CssNode *, int *);
int css_selector_match_filtered(const CssSelector *, const CssNode *, const CssNode *,
                                const CssNodeFilter *, CssAncestors *, int *);
void css_names_add(const CssNode *, CssNames *);
int css_selector_structural_target(const CssSelector *, const CssNodeFilter *,
                                   CssAncestors *, const CssNames *);
unsigned css_observed_states(const char *, int custom_properties);
int css_tree_info_needed(void);
int css_sibling_info_needed(void);
unsigned css_relative_states(void);
int css_structural_target(const CssNode *node, const CssNames *names);
uint64_t css_selector_parent_classes(const CssSelector *selector);
uint64_t css_selector_path_tags(const CssSelector *selector);
uint64_t css_node_path_tags(const CssNode *node);
/* :has() results at one element, 64 loaded conditions to a word. */
void css_relation_pass(int active);
void css_relation_names(const CssNames *names);
int css_relation_words(void);
uint64_t css_relation_word(const CssNode *node, int word);
int css_text_is_empty(const char *);
int css_selector_affects_descendants(const CssSelector *, const CssNode *,
                                     unsigned changed, int custom_properties);
unsigned css_ancestor_states(void);
void css_filter_node(const CssNode *, CssNodeFilter *);
int css_filter_allows(const CssFilter *, const CssNodeFilter *);
const char *css_property_name(const char *name);
int css_declaration(const char **, CssDeclaration *);
int css_property_inherits(const char *);
int css_specified_value(const char *, const char *, char[512]);
void css_writing_declarations(const CssProperty *, Style *, const Style *,
                              int important);
void css_color_declarations(const CssProperty *, Style *, const Style *, int important);
uint64_t css_keyframe_declarations(const CssProperty *, Style *, const Style *,
                                   const char *);
void css_declarations(const CssProperty *, Style *, const Style *parent, const char *,
                      int important, const char *scope);
void css_definitions_reset(void);
void css_define(char *, const char *, int);
void css_registered_initials(int);
void css_cascade_variable(const char *, const char *);
const char *css_variable_at(const char *, int);
void css_variables_reset(void);
void css_variable(const char *, const char *);
int css_variables_mark(void);
void css_variables_rewind(int);
void css_cache_clear(void);
int css_text_property(const char *, const char *, Style *);
int css_clamp_property(const char *, const char *, Style *, const Style *);
int css_text_wrap(const char *, const char *, Style *, const Style *);
int css_shadows(const char *, BoxShadows *, const Style *, const Style *);
int css_container_size_matches(const char *, int, int, int);
int css_media_configure(const char *, const char *);
int css_media_matches(const char *, int, int);
int css_viewport_extent(int vertical);
uint64_t css_cache_identity(const CssNode *);
void css_cache_reuse(const CssNode *, uint64_t);
int css_cache_get(const CssNode *, Style *);
void css_cache_put(const Style *);
void css_root_font_size(double);
/* Applies what decides the font size, and nothing else, to FONT. */
void css_font_size_declarations(const CssProperty *, Style *font, const Style *parent,
                                int important);
double css_font_reference(const Style *, const Style *parent);
/* What 1em means from here on, or 0 to find it in each list of declarations. */
void css_em_settle(double);
int css_parse_length(const char *, int *, int *, int, int);
int css_parse_length_float(const char *, int *, double *, int, int);
#endif
