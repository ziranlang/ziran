#ifndef ZIRAN_OOXML_H
#define ZIRAN_OOXML_H

#include <stddef.h>

/* Read DOCX (pptx == 0) or PPTX. On success free *out with free().
   On rejection returns zero and clears *out. */
int ziran_ooxml_text(const unsigned char *bytes, size_t length, int pptx, char **out);

#endif
