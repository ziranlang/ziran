/* Language-neutral public type descriptors for typed exports.
 *
 * The frontend's Type* trees are walked into a flat word table on the ZX
 * program: interned descriptors that the image can carry beside each export
 * regardless of the source language. Scalars reuse the runtime value kinds;
 * BYTES and UNKNOWN are descriptor-space extensions. */
#ifndef ZIRAN_TYPE_RECORDS_H
#define ZIRAN_TYPE_RECORDS_H

#include "source.h"

/* Descriptor tags: the low 16 bits of a tag word. */
enum {
  TYPE_RECORD_SCALAR = 0,
  TYPE_RECORD_ARRAY = 1,
  TYPE_RECORD_OBJECT = 2,
  TYPE_RECORD_FUNCTION = 3,
  TYPE_RECORD_UNION = 4,
  TYPE_RECORD_NAMED = 5
};

/* Scalar kinds beyond the runtime value kinds (ZX_VOID..ZX_PROMISE). */
#define TYPE_RECORD_BYTES 12
#define TYPE_RECORD_UNKNOWN 13

typedef struct TypeRecorder TypeRecorder;

/* Starts a capture. The program receives the flat descriptor table. */
TypeRecorder *type_records_start(ZxRuntime *runtime);

/* Describes one exported value's type and returns the descriptor index,
 * UINT32_MAX when there is no symbol. Never fails: a type the vocabulary
 * cannot express becomes UNKNOWN, so TypeScript text stays the gate. */
uint32_t type_records_export(TypeRecorder *, Frontend *, SourceModule *module, Type *,
                             Node *node);

/* Frees the capture map. The descriptor table stays on the program. */
void type_records_finish(TypeRecorder *);

/* Prints every typed export of the root module from the descriptor table. */
void type_records_dump(ZxRuntime *, FILE *out);

#endif
