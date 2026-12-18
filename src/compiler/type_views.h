/* Per-language views projected from the image's descriptor table.
 *
 * The descriptors are the one public type source: an import binds from
 * them, and these emitters render the same table for editors and readers.
 * TypeScript gets declarations, C a header, Lua annotation comments and
 * Python a stub; nothing here feeds the compiler back. */
#ifndef ZIRAN_TYPE_VIEWS_H
#define ZIRAN_TYPE_VIEWS_H

#include <stdio.h>

#include "../zx/runtime.h"

void type_views_ts(ZxRuntime *, FILE *out);

/* The TypeScript view with extra descriptor roots: a C module's declared
   public types print even when no export references them. */
void type_views_ts_roots(ZxRuntime *, FILE *out, const uint32_t *roots,
                         uint32_t root_count);

void type_views_header(ZxRuntime *, FILE *out);
void type_views_lua(ZxRuntime *, FILE *out);
void type_views_python(ZxRuntime *, FILE *out);

#endif
