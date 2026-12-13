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
                                       "gamepadconnected",
                                       "gamepaddisconnected",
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
                                        "animationcancel",
                                        "animationend",
                                        "animationiteration",
                                        "animationstart",
                                        "auxclick",
                                        "beforecopy",
                                        "beforecut",
                                        "beforeinput",
                                        "beforematch",
                                        "beforepaste",
                                        "beforetoggle",
                                        "beforexrselect",
                                        "cancel",
                                        "canplay",
                                        "canplaythrough",
                                        "change",
                                        "click",
                                        "close",
                                        "command",
                                        "contentvisibilityautostatechange",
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
                                        "fullscreenchange",
                                        "fullscreenerror",
                                        "gotpointercapture",
                                        "input",
                                        "invalid",
                                        "keydown",
                                        "keypress",
                                        "keyup",
                                        "loadeddata",
                                        "loadedmetadata",
                                        "loadstart",
                                        "lostpointercapture",
                                        "mousedown",
                                        "mouseenter",
                                        "mouseleave",
                                        "mousemove",
                                        "mouseout",
                                        "mouseover",
                                        "mouseup",
                                        "mousewheel",
                                        "paste",
                                        "pause",
                                        "play",
                                        "playing",
                                        "pointercancel",
                                        "pointerdown",
                                        "pointerenter",
                                        "pointerleave",
                                        "pointermove",
                                        "pointerout",
                                        "pointerover",
                                        "pointerrawupdate",
                                        "pointerup",
                                        "progress",
                                        "ratechange",
                                        "reset",
                                        "scrollend",
                                        "scrollsnapchange",
                                        "scrollsnapchanging",
                                        "search",
                                        "securitypolicyviolation",
                                        "seeked",
                                        "seeking",
                                        "select",
                                        "selectionchange",
                                        "selectstart",
                                        "slotchange",
                                        "stalled",
                                        "submit",
                                        "suspend",
                                        "timeupdate",
                                        "toggle",
                                        "touchcancel",
                                        "touchend",
                                        "touchmove",
                                        "touchstart",
                                        "transitioncancel",
                                        "transitionend",
                                        "transitionrun",
                                        "transitionstart",
                                        "volumechange",
                                        "waiting",
                                        "webkitfullscreenchange",
                                        "webkitfullscreenerror",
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
  int video = !strcmp(node->name, "video");
  int media = video || !strcmp(node->name, "audio");
  if (contains(element, type) ||
      (media && (!strcmp(type, "encrypted") || !strcmp(type, "waitingforkey"))) ||
      (video && (!strcmp(type, "enterpictureinpicture") ||
                 !strcmp(type, "leavepictureinpicture")))) {
    return (HtmlHandler){HTML_ELEMENT_HANDLER, type};
  }
  for (size_t i = 0; prefixed[i]; ++i) {
    if (html_ascii_equal(type, prefixed[i])) {
      return (HtmlHandler){HTML_ELEMENT_HANDLER, prefixed[i]};
    }
  }
  return none;
}
