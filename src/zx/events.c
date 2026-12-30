/* UI event data is ordinary ZX values, with no machine instructions or builtins. */
#include "events.h"
#include "../platform.h"

ZxValue zx_event_call(ZxRuntime *r, ZxValue handler, ZxValue payload) {
  int empty = handler.heap->builtin >= 0 && !zx_builtin_arity(handler.heap->builtin);
  /* Native handlers have no frame. Variadic handlers can collect before
   * copying the event from the caller's argument list into their own. */
  ZxValue values[] = {handler, payload};
  ZxRoots roots = {r->roots, values, empty ? 1 : 2};
  r->roots = &roots;
  ZxValue result = zx_call(r, handler, empty ? NULL : &values[1], empty ? 0 : 1);
  r->roots = roots.parent;
  return result;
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
  return zx_wheel_delta_event(r, x, y, 0, pixels, modifiers);
}

ZxValue zx_wheel_delta_event(ZxRuntime *r, int x, int y, int dx, int dy,
                             unsigned modifiers) {
  const char *names[] = {"clientX",   "clientY",  "deltaX",  "deltaY", "deltaZ",
                         "deltaMode", "shiftKey", "ctrlKey", "altKey"};
  ZxValue values[] = {zx_number(x),
                      zx_number(y),
                      zx_number(dx),
                      zx_number(dy),
                      zx_number(0),
                      zx_number(0),
                      zx_boolean(modifiers & PlatformShift),
                      zx_boolean(modifiers & PlatformControl),
                      zx_boolean(modifiers & PlatformAlt)};
  return event(r, names, values, 9);
}

ZxValue zx_scroll_event(ZxRuntime *r, int x, int y, int width, int height, int max_x,
                        int max_y) {
  const char *names[] = {"scrollLeft",   "scrollTop",   "clientWidth",
                         "clientHeight", "scrollWidth", "scrollHeight"};
  ZxValue values[] = {zx_number(x),
                      zx_number(y),
                      zx_number(width),
                      zx_number(height),
                      zx_number((double)width + max_x),
                      zx_number((double)height + max_y)};
  ZxValue target = event(r, names, values, 6);
  const char *fields[] = {"currentTarget", "target"};
  ZxValue targets[] = {target, target};
  return event(r, fields, targets, 2);
}

ZxValue zx_toggle_event(ZxRuntime *r, int open) {
  const char *states[] = {"closed", "open"}, *key = "open";
  ZxValue roots[] = {zx_boolean(open), zx_void(), zx_void(), zx_void()};
  ZxRoots guard = {r->roots, roots, 4};
  r->roots = &guard;
  roots[1] = event(r, &key, roots, 1);
  roots[2] = zx_utf8(r, states[!open]);
  roots[3] = zx_utf8(r, states[open]);
  const char *names[] = {"oldState", "newState", "currentTarget", "target"};
  ZxValue values[] = {roots[2], roots[3], roots[1], roots[1]};
  ZxValue result = event(r, names, values, 4);
  r->roots = guard.parent;
  return result;
}

ZxValue zx_layout_event(ZxRuntime *r, int x, int y, int width, int height) {
  const char *names[] = {"x", "y", "width", "height"};
  ZxValue values[] = {zx_number(x), zx_number(y), zx_number(width), zx_number(height)};
  return event(r, names, values, 4);
}

ZxValue zx_key_event(ZxRuntime *r, unsigned long key, const char *text,
                     unsigned modifiers) {
  /* X11 gives shortcuts such as Control+/ a control character as text. */
  const char *name = text && (unsigned char)*text >= ' ' && *text != 0x7f ? text : "";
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
  case 0xff89:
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
  case 0xff95:
    name = "Home";
    break;
  case 0xff51:
  case 0xff96:
    name = "ArrowLeft";
    break;
  case 0xff52:
  case 0xff97:
    name = "ArrowUp";
    break;
  case 0xff53:
  case 0xff98:
    name = "ArrowRight";
    break;
  case 0xff54:
  case 0xff99:
    name = "ArrowDown";
    break;
  case 0xff55:
  case 0xff9a:
    name = "PageUp";
    break;
  case 0xff56:
  case 0xff9b:
    name = "PageDown";
    break;
  case 0xff57:
  case 0xff9c:
    name = "End";
    break;
  case 0xff63:
  case 0xff9e:
    name = "Insert";
    break;
  case 0xffff:
  case 0xff9f:
    name = "Delete";
    break;
  case 0xff67:
    name = "ContextMenu";
    break;
  case 0x1008ff26:
    name = "BrowserBack";
    break;
  case 0x1008ff27:
    name = "BrowserForward";
    break;
  case 0x1008ff29:
  case 0x1008ff73:
    name = "BrowserRefresh";
    break;
  case 0x1008ff1b:
    name = "BrowserSearch";
    break;
  case 0xffab:
    name = "+";
    break;
  case 0xffad:
    name = "-";
    break;
  case 0xffe1:
  case 0xffe2:
    name = "Shift";
    break;
  case 0xffe3:
  case 0xffe4:
    name = "Control";
    break;
  case 0xffe9:
  case 0xffea:
    name = "Alt";
    break;
  case 0xffe7:
  case 0xffe8:
  case 0xffeb:
  case 0xffec:
    name = "Meta";
    break;
  case 0xfe03:
    name = "AltGraph";
    break;
  case 0xffe5:
    name = "CapsLock";
    break;
  case ' ':
    name = " ";
    break;
  }
  static const char *const function_keys[] = {
      "F1",  "F2",  "F3",  "F4",  "F5",  "F6",  "F7",  "F8",  "F9",
      "F10", "F11", "F12", "F13", "F14", "F15", "F16", "F17", "F18",
      "F19", "F20", "F21", "F22", "F23", "F24", "F25", "F26", "F27",
      "F28", "F29", "F30", "F31", "F32", "F33", "F34", "F35"};
  if (key >= 0xffb0 && key <= 0xffb9) {
    letter[0] = (char)('0' + key - 0xffb0);
    letter[1] = 0;
    name = letter;
  } else if (key >= 0xffbe && key <= 0xffe0) {
    name = function_keys[key - 0xffbe];
  } else if (key >= 0xfe50 && key <= 0xfe93) {
    name = "Dead";
  }
  /* A shortcut has a key but enters no text. */
  char character[5];
  uint32_t point = key >= 0x1000000 ? (uint32_t)(key - 0x1000000) : (uint32_t)key;
  if (!*name && ((key > ' ' && key < 0x7f) || (key > 0xa0 && key < 0x100) ||
                 (key >= 0x1000100 && key <= 0x110ffff))) {
    int length = point < 0x80 ? 1 : point < 0x800 ? 2 : point < 0x10000 ? 3 : 4;
    static const unsigned char lead[] = {0, 0, 0xc0, 0xe0, 0xf0};
    character[length] = 0;
    for (int i = length - 1; i > 0; i--, point >>= 6) {
      character[i] = (char)(0x80 | (point & 0x3f));
    }
    character[0] = (char)(lead[length] | point);
    name = character;
  }
  const char *names[] = {"key", "shiftKey", "ctrlKey", "altKey"};
  ZxValue values[] = {zx_utf8(r, name), zx_boolean(modifiers & PlatformShift),
                      zx_boolean(modifiers & PlatformControl),
                      zx_boolean(modifiers & PlatformAlt)};
  return event(r, names, values, 4);
}
