#ifndef ZIRAN_COMPILER_DISTRIBUTION_H
#define ZIRAN_COMPILER_DISTRIBUTION_H
#include <stdlib.h>
#include <string.h>

/* Build inputs only; runtime environment and issuer replies cannot change them. */
static const char *distribution_edition(void) {
  const char *edition = getenv("ZIRAN_DISTRIBUTION");
  if (!edition || !*edition) {
    return "unknown";
  }
  if (strcmp(edition, "direct") && strcmp(edition, "fdroid") &&
      strcmp(edition, "gplay") && strcmp(edition, "unknown")) {
    zx_error("ZIRAN_DISTRIBUTION must be direct, fdroid, gplay or unknown");
  }
  return edition;
}

static int distribution_capability(const char *name) {
  const char *walt = getenv("ZIRAN_WALT_PAY");
  if (walt && strcmp(walt, "0") && strcmp(walt, "1")) {
    zx_error("ZIRAN_WALT_PAY must be 0 or 1");
  }
  return !strcmp(name, "waltPay") && !strcmp(distribution_edition(), "direct") &&
         walt && !strcmp(walt, "1");
}
#endif
