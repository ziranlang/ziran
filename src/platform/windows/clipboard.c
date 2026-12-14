#include "host.h"
#include <stdlib.h>
#include <string.h>

char *zx_windows_clipboard_read(HWND owner) {
  if (!OpenClipboard(owner)) {
    return NULL;
  }
  HANDLE data = GetClipboardData(CF_UNICODETEXT);
  const WCHAR *text = data ? GlobalLock(data) : NULL;
  char *result = text ? zx_windows_utf8(text) : NULL;
  if (text) {
    GlobalUnlock(data);
  }
  CloseClipboard();
  return result;
}

DWORD zx_windows_clipboard_write(HWND owner, const char *text) {
  WCHAR *wide = zx_windows_wide(text);
  if (!wide) {
    return 0;
  }
  size_t bytes = (wcslen(wide) + 1) * sizeof *wide;
  HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, bytes);
  WCHAR *target = data ? GlobalLock(data) : NULL;
  DWORD revision = 0;
  if (target) {
    memcpy(target, wide, bytes);
    GlobalUnlock(data);
    if (owner && OpenClipboard(owner)) {
      if (EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, data)) {
        data = NULL;
        revision = GetClipboardSequenceNumber();
      }
      CloseClipboard();
      // Closing publishes synthesized formats and can advance the sequence.
      // Reopen before observing it so another clipboard owner cannot be
      // mistaken for the text that this write just installed.
      if (revision && OpenClipboard(owner)) {
        revision = GetClipboardOwner() == owner ? GetClipboardSequenceNumber() : 0;
        CloseClipboard();
      } else {
        revision = 0;
      }
    }
  }
  if (data) {
    GlobalFree(data);
  }
  free(wide);
  return revision;
}

int zx_windows_clipboard_clear(DWORD revision) {
  if (!revision || !OpenClipboard(NULL)) {
    return 0;
  }
  int ok = GetClipboardSequenceNumber() == revision && EmptyClipboard();
  CloseClipboard();
  return ok;
}
