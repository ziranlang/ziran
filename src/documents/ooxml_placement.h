#ifndef ZIRAN_OOXML_PLACEMENT_H
#define ZIRAN_OOXML_PLACEMENT_H

#include "ooxml_structure.h"
#include "../../modules/spreadsheet/xml.h"
#include "../../modules/zip/archive.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
  const char *name;
  uint8_t space, attribute;
  uint16_t next;
} Field;

typedef struct {
  const XmlSpace *namespaces;
  const Field *fields;
  const uint16_t *offsets;
} OoxmlGrammar;

static const Field *lookup(const OoxmlGrammar *grammar, unsigned state, int space,
                           int attribute, const char *name) {
  for (unsigned i = grammar->offsets[state]; i < grammar->offsets[state + 1]; ++i) {
    const Field *field = &grammar->fields[i];
    if (field->space == space && field->attribute == attribute &&
        !strcmp(field->name, name)) {
      return field;
    }
  }
  return NULL;
}

static int misplaced(OoxmlPlacement *issue, const Field *parent, const char *name,
                     int attribute) {
  if (parent) {
    strncpy(issue->parent, parent->name, sizeof(issue->parent) - 1);
  }
  strncpy(issue->member, name, sizeof(issue->member) - 1);
  issue->attribute = attribute;
  return 0;
}

static int check(const OoxmlGrammar *grammar, XmlReader *reader,
                 OoxmlPlacement *issue) {
  const Field *stack[XML_DEPTH + 1] = {NULL};
  XmlEvent event;
  while ((event = xml_next(reader)) != XML_END) {
    if (event == XML_FAILED) {
      return -1;
    }
    if (event != XML_OPEN) {
      continue;
    }
    int depth = reader->depth;
    if (depth < 1 || depth > XML_DEPTH || (depth == 1 && stack[1])) {
      return -1;
    }
    const Field *parent = stack[depth - 1];
    const Field *field =
        lookup(grammar, parent ? parent->next : 0, reader->space, 0, reader->name);
    if (!field) {
      return misplaced(issue, parent, reader->name, 0);
    }
    stack[depth] = field;
    for (int i = 0; i < reader->attribute_count; ++i) {
      const XmlAttribute *attr = &reader->attributes[i];
      const char *name = reader->store.text + attr->name;
      int space = attr->space;
      /* The XML reader reserves xml: even without an explicit declaration. */
      if (space == XML_UNKNOWN && attr->address == SIZE_MAX) {
        for (const XmlSpace *ns = grammar->namespaces; ns->address; ns++) {
          if (!strcmp(ns->address, "http://www.w3.org/XML/1998/namespace")) {
            space = ns->number;
            break;
          }
        }
      }
      if (!lookup(grammar, field->next, space, 1, name)) {
        return misplaced(issue, field, name, 1);
      }
    }
  }
  return stack[1] ? 1 : -1;
}

static int check_part(const OoxmlGrammar *grammar, const unsigned char *bytes,
                      size_t length, const char *part, OoxmlPlacement *issue) {
  ZiranZipArchive archive = {0};
  int result = -1;
  if (!bytes || !part || !issue) {
    return -1;
  }
  memset(issue, 0, sizeof(*issue));
  if (ziran_zip_parse(&archive, bytes, length)) {
    for (size_t i = 0; i < archive.count; ++i) {
      if (strcmp(archive.entries[i].name, part)) {
        continue;
      }
      unsigned char *data = ziran_zip_read(&archive, i);
      XmlReader *reader = calloc(1, sizeof(*reader));
      if (data && reader) {
        xml_start(reader, data, archive.entries[i].size, grammar->namespaces);
        result = check(grammar, reader, issue);
        xml_finish(reader);
      }
      free(reader);
      free(data);
      break;
    }
  }
  ziran_zip_clear(&archive);
  return result;
}

#endif
