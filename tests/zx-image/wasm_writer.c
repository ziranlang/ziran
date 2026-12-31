/* Exercise the production module writer without a live browser heap. */
#include "zx/wasm/writer.h"
#include <assert.h>

int main(void) {
  Module m = {0};
  Signature s = spelled("i:i");
  uint32_t type = signature(&m, &s);
  /* Force a multi-byte function index for the internal call. The import
     identities are table slots, never addresses in the compiler process. */
  for (uint32_t i = 0; i < 128; i++) {
    assert(import(&m, 1000 + i, "i:i") == i);
  }
  assert(import(&m, 1000, "i:i") == 0 && m.import_count == 128);
  Body bodies[2] = {{0}};
  Fixup local = {4, LOCAL_FUNCTION}, helper = {4, 127};
  const unsigned char code[] = {0, 0x20, 0, 0x10, 0x0b};
  for (unsigned i = 0; i < 2; i++) {
    bodies[i].signature = type;
    bodies[i].fixups = i ? &helper : &local;
    bodies[i].fixup_count = 1;
    put(&bodies[i].code, code, sizeof code);
  }
  Bytes first = {0}, second = {0};
  assemble(&m, bodies, 2, 1, 130, &first);
  assert(!first.failed);
  assert(bodies[0].linked_size == sizeof code + 2);
  assert(bodies[1].linked_size == sizeof code + 1);
  for (uint32_t i = 0; i < m.import_count; i++) {
    m.imports[i].pointer += 2000;
  }
  assemble(&m, bodies, 2, 1, 130, &second);
  assert(!second.failed && first.used == second.used &&
         !memcmp(first.data, second.data, first.used));
  assert(fwrite(first.data, 1, first.used, stdout) == first.used);
  /* Even before inserting the two-byte target, this would fill an entire
     section. Reject the layout before trying to copy any body bytes. */
  bodies[0].code.used = UINT32_MAX - 2;
  Bytes overflow = {0};
  assemble(&m, bodies, 2, 1, 130, &overflow);
  assert(overflow.failed && !overflow.data);
  bodies[0].code.used = sizeof code;
  Fixup bad[] = {{4, LOCAL_FUNCTION + 1}, {4, 128}, {SIZE_MAX, 0}, {3, 0}, {0, 0}};
  for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
    Bytes rejected = {0};
    bodies[0].fixups = &bad[i];
    assemble(&m, bodies, 2, 1, 130, &rejected);
    assert(rejected.failed && !rejected.data);
  }
  Fixup duplicate[] = {local, local};
  bodies[0].fixups = duplicate;
  bodies[0].fixup_count = 2;
  Bytes rejected = {0};
  assemble(&m, bodies, 2, 1, 130, &rejected);
  assert(rejected.failed && !rejected.data);
  assert(!m.failed);
  import(&m, 3000, "d:i");
  assert(m.failed);
  free(first.data);
  free(second.data);
  free(bodies[0].code.data);
  free(bodies[1].code.data);
  free(m.imports);
  free(m.signatures);
  return 0;
}
