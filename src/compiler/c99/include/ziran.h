/* Ziran host capability boundary. These calls leave the portable module and
 * run host code; everything above them stays portable C99. */
#ifndef ZIRAN_HOST_H
#define ZIRAN_HOST_H

/* Prints text through the host output capability. */
void zx_print(const char *text);

/* Calls a host service by name with a request value. */
int zx_service(const char *name);

#endif
