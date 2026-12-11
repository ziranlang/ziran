#include "internal.h"
#include <string.h>

static int contains(const char *const *names, const char *name) {
  for (size_t i = 0; names[i]; ++i) {
    if (!strcmp(names[i], name)) {
      return 1;
    }
  }
  return 0;
}

HtmlHandler html_event_handler(const HtmlNode *node, const HtmlAttribute *attribute) {
  /* Attribute names on parsed HTML elements are already ASCII lowercase.
     WindowEventHandlers are exposed only on body and frameset. Six names
     from GlobalEventHandlers are redirected there as well. */
  static const char *const window[] = {"afterprint",
                                       "beforeprint",
                                       "beforeunload",
                                       "hashchange",
                                       "languagechange",
                                       "message",
                                       "messageerror",
                                       "offline",
                                       "online",
                                       "pagehide",
                                       "pagereveal",
                                       "pageshow",
                                       "pageswap",
                                       "popstate",
                                       "rejectionhandled",
                                       "storage",
                                       "unhandledrejection",
                                       "unload",
                                       NULL};
  static const char *const reflected[] = {"blur",   "error",  "focus", "load",
                                          "resize", "scroll", NULL};
  static const char *const element[] = {"abort",
                                        "auxclick",
                                        "beforeinput",
                                        "beforematch",
                                        "beforetoggle",
                                        "cancel",
                                        "canplay",
                                        "canplaythrough",
                                        "change",
                                        "click",
                                        "close",
                                        "command",
                                        "contextlost",
                                        "contextmenu",
                                        "contextrestored",
                                        "copy",
                                        "cuechange",
                                        "cut",
                                        "dblclick",
                                        "drag",
                                        "dragend",
                                        "dragenter",
                                        "dragleave",
                                        "dragover",
                                        "dragstart",
                                        "drop",
                                        "durationchange",
                                        "emptied",
                                        "ended",
                                        "formdata",
                                        "input",
                                        "invalid",
                                        "keydown",
                                        "keypress",
                                        "keyup",
                                        "loadeddata",
                                        "loadedmetadata",
                                        "loadstart",
                                        "mousedown",
                                        "mouseenter",
                                        "mouseleave",
                                        "mousemove",
                                        "mouseout",
                                        "mouseover",
                                        "mouseup",
                                        "paste",
                                        "pause",
                                        "play",
                                        "playing",
                                        "progress",
                                        "ratechange",
                                        "reset",
                                        "scrollend",
                                        "securitypolicyviolation",
                                        "seeked",
                                        "seeking",
                                        "select",
                                        "slotchange",
                                        "stalled",
                                        "submit",
                                        "suspend",
                                        "timeupdate",
                                        "toggle",
                                        "volumechange",
                                        "waiting",
                                        "wheel",
                                        NULL};
  static const char *const prefixed[] = {
      "webkitAnimationEnd", "webkitAnimationIteration", "webkitAnimationStart",
      "webkitTransitionEnd", NULL};
  HtmlHandler none = {HTML_NO_HANDLER, NULL};
  if (!node || node->type != HTML_ELEMENT || !node->name || !attribute ||
      !attribute->name || strncmp(attribute->name, "on", 2)) {
    return none;
  }
  const char *type = attribute->name + 2;
  int mirror = !strcmp(node->name, "body") || !strcmp(node->name, "frameset");
  if (contains(reflected, type)) {
    return (HtmlHandler){mirror ? HTML_WINDOW_HANDLER : HTML_ELEMENT_HANDLER, type};
  }
  if (mirror && contains(window, type)) {
    return (HtmlHandler){HTML_WINDOW_HANDLER, type};
  }
  if (contains(element, type)) {
    return (HtmlHandler){HTML_ELEMENT_HANDLER, type};
  }
  for (size_t i = 0; prefixed[i]; ++i) {
    if (html_ascii_equal(type, prefixed[i])) {
      return (HtmlHandler){HTML_ELEMENT_HANDLER, prefixed[i]};
    }
  }
  return none;
}
