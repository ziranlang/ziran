#ifndef ZIRAN_HTML_DOM_H
#define ZIRAN_HTML_DOM_H
#include "zx/runtime.h"

/* Install a lazy, display-independent document on a native runner. */
void html_dom_install(ZxRuntime *runtime);
void html_dom_visibility(ZxRuntime *runtime, int hidden);
/* Run one ready task, or return the delay in ms (-1 for an empty queue). */
double html_dom_pump(ZxRuntime *runtime);
/* The same delay without running a task, unless RUN is set. */
double html_dom_timers(ZxRuntime *runtime, int run);

#endif
