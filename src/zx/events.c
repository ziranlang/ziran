/* UI event data is ordinary ZX values, with no machine instructions or builtins. */
#include "events.h"
#include "../platform.h"

ZxValue zx_event_call(ZxRuntime *r, ZxValue handler, ZxValue payload) {
  size_t count = handler.heap->builtin != -1 ||
                         r->program.functions[handler.heap->function].arity > 0
                     ? 1
                     : 0;
  return zx_call(r, handler, count ? &payload : NULL, count);
}

static ZxValue event(ZxRuntime *r, const char **names, ZxValue *values, size_t count) {
  ZxValue keys[9];
  for (size_t i = 0; i < count; i++) {
    keys[i] = zx_utf8(r, names[i]);
  }
  return zx_object(r, keys, values, count);
}

ZxValue zx_click_event(ZxRuntime *r, int x, int y, int detail, unsigned modifiers) {
  const char *names[] = {"clientX",  "clientY", "button", "detail",
                         "shiftKey", "ctrlKey", "altKey"};
  ZxValue values[] = {zx_number(x),
                      zx_number(y),
                      zx_number(0),
                      zx_number(detail),
                      zx_boolean(modifiers & PlatformShift),
                      zx_boolean(modifiers & PlatformControl),
                      zx_boolean(modifiers & PlatformAlt)};
  return event(r, names, values, 7);
}

ZxValue zx_pointer_event(ZxRuntime *r, int x, int y, int button, unsigned modifiers,
                         const char *type) {
  const char *names[] = {"clientX",  "clientY", "button", "detail",
                         "shiftKey", "ctrlKey", "altKey", "pointerType"};
  ZxValue values[] = {zx_number(x),
                      zx_number(y),
                      zx_number(button),
                      zx_number(0),
                      zx_boolean(modifiers & PlatformShift),
                      zx_boolean(modifiers & PlatformControl),
                      zx_boolean(modifiers & PlatformAlt),
                      zx_utf8(r, type)};
  return event(r, names, values, 8);
}

ZxValue zx_wheel_event(ZxRuntime *r, int x, int y, int pixels, unsigned modifiers) {
  const char *names[] = {"clientX",   "clientY",  "deltaX",  "deltaY", "deltaZ",
                         "deltaMode", "shiftKey", "ctrlKey", "altKey"};
  ZxValue values[] = {zx_number(x),
                      zx_number(y),
                      zx_number(0),
                      zx_number(pixels),
                      zx_number(0),
                      zx_number(0),
                      zx_boolean(modifiers & PlatformShift),
                      zx_boolean(modifiers & PlatformControl),
                      zx_boolean(modifiers & PlatformAlt)};
  return event(r, names, values, 9);
}

ZxValue zx_key_event(ZxRuntime *r, unsigned long key, const char *text,
                     unsigned modifiers) {
  const char *name = text ? text : "";
  static char letter[2];
  if ((modifiers & PlatformControl) &&
      !((modifiers & PlatformAlt) && (modifiers & PlatformShift)) &&
      ((key >= 'a' && key <= 'z') || (key >= 'A' && key <= 'Z'))) {
    /* Control combinations deliver the letter as a C0 control byte through
       the text layer; the event name is the letter, like browsers. */
    unsigned long lower = key | 0x20;
    letter[0] = (char)(lower + ((modifiers & PlatformShift) ? 'A' - 'a' : 0));
    letter[1] = 0;
    name = letter;
  } else if ((modifiers & PlatformControl) && key >= '0' && key <= '9') {
    letter[0] = (char)key;
    letter[1] = 0;
    name = letter;
  }
  switch (key) {
  case 0xff08:
    name = "Backspace";
    break;
  case 0xff09:
  case 0xfe20:
    name = "Tab";
    break;
  case 0xff0d:
  case 0xff8d:
    name = "Enter";
    break;
  case 0xff1b:
    name = "Escape";
    break;
  case 0xff50:
    name = "Home";
    break;
  case 0xff51:
    name = "ArrowLeft";
    break;
  case 0xff52:
    name = "ArrowUp";
    break;
  case 0xff53:
    name = "ArrowRight";
    break;
  case 0xff54:
    name = "ArrowDown";
    break;
  case 0xff55:
    name = "PageUp";
    break;
  case 0xff56:
    name = "PageDown";
    break;
  case 0xff57:
    name = "End";
    break;
  case 0xff63:
    name = "Insert";
    break;
  case 0xffff:
    name = "Delete";
    break;
  case ' ':
    name = " ";
    break;
  }
  static const char *function_keys[] = {"F1", "F2", "F3", "F4",  "F5",  "F6",
                                        "F7", "F8", "F9", "F10", "F11", "F12"};
  if (key >= 0xffbe && key <= 0xffc9) {
    name = function_keys[key - 0xffbe];
  }
  const char *names[] = {"key", "shiftKey", "ctrlKey", "altKey"};
  ZxValue values[] = {zx_utf8(r, name), zx_boolean(modifiers & PlatformShift),
                      zx_boolean(modifiers & PlatformControl),
                      zx_boolean(modifiers & PlatformAlt)};
  return event(r, names, values, 4);
}
