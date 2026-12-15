/* Observe the actual free calls made by raylib, including nested ownership.
 * The reference linker interposes on the pinned static archive. ZX compiles
 * the same observer into header calls. Both always forward to the allocator.
 * Record each address before release and immediately forget it. */
#include <stdio.h>
#include <stdlib.h>
#ifndef RAYLIB_REFERENCE
#define OBSERVER_LOCAL
#else
/* Ignore unrelated frees on upstream driver or mixer threads. */
#define OBSERVER_LOCAL __thread
#endif
static OBSERVER_LOCAL void *watched[12];
static OBSERVER_LOCAL int watching, released;

static void watch(void *pointer) {
  if (watching >= 12) {
    abort();
  }
  watched[watching++] = pointer;
}

static void record_free(void *pointer) {
  if (!pointer) {
    return;
  }
  for (int i = 0; i < watching; i++) {
    if (watched[i] == pointer) {
      watched[i] = NULL;
      released |= 1 << i;
      break;
    }
  }
}

static int release_mask(void) {
  int mask = released;
#ifdef RAYLIB_REFERENCE
  if (!watching || mask != (1 << watching) - 1) {
    fprintf(stderr, "Incomplete reference release: %d of %d\n", mask,
            (1 << watching) - 1);
    abort();
  }
#endif
  watching = released = 0;
  return mask;
}

#ifndef RAYLIB_REFERENCE
static void observed_free(void *pointer) {
  record_free(pointer);
  free(pointer);
}

#define free observed_free
#else
void __real_free(void *pointer);

void __wrap_free(void *pointer) {
  record_free(pointer);
  __real_free(pointer);
}
#endif
#include <raylib.h>
#ifndef RAYLIB_REFERENCE
#undef free
#endif
#undef OBSERVER_LOCAL
