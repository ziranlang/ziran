#ifndef ZIRAN_OOXML_FRAGMENT_H
#define ZIRAN_OOXML_FRAGMENT_H

#include <stddef.h>

/* Screen a single XML fragment against a named ECMA-376 declaration. The
 * namespace URI selects the edition. Global elements require their own root
 * name. For types and groups, the outer tag only supplies attributes and
 * content. Global attributes are supplied on this container as well.
 * Checks member placement, required attributes and lexical constraints.
 * This is not full XSD validation: order, particle cardinality, cross-part
 * references, wildcard contents and complete built-in value spaces are outside
 * the screen. Returns 1 on acceptance and 0 on rejection or unreadable input. */
int ooxml_check_fragment(const char *uri, const char *name, const void *xml,
                         size_t length);

#endif
