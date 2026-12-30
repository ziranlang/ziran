/* Right clicks in tests/windows/menu.tsx, as on Windows: the menu of a field offers
 * Undo, Cut, Copy, Paste, Delete and Select all, and the menu of text that can be
 * selected Copy and Select all, each greyed out where it cannot act. Chosen items act
 * on the field, whose value the title tells. Empty space gives no menu. The driver
 * chooses with keys posted to the menu and never Copy or Cut, so the clipboard stays as
 * it is. Usage: menu.exe <ziran-run.exe> <menu.zx>. */
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef MN_GETHMENU
#define MN_GETHMENU 0x01E1
#endif

static HWND app;
static DWORD app_process;
static int app_width = 320; /* The width of the client area in pixels. */

static void fail(const char *step, const char *detail) {
  fprintf(stderr, "menu: %s: %s\n", step, detail);
  if (app) {
    PostMessageW(app, WM_CLOSE, 0, 0);
  }
  exit(1);
}

static void pump(int milliseconds) {
  DWORD end = GetTickCount() + (DWORD)milliseconds;
  while (GetTickCount() < end) {
    Sleep(20);
  }
}

static void title(char *out, int size) {
  WCHAR wide[128];
  int length = GetWindowTextW(app, wide, 128);
  WideCharToMultiByte(CP_UTF8, 0, wide, length < 0 ? 0 : length + 1, out, size, NULL,
                      NULL);
}

static void wait_title(const char *step, const char *wanted) {
  char now[256] = "";
  for (DWORD end = GetTickCount() + 5000; GetTickCount() < end; pump(50)) {
    title(now, sizeof now);
    if (!strcmp(now, wanted)) {
      printf("%s: title '%s'\n", step, now);
      return;
    }
  }
  char detail[600];
  snprintf(detail, sizeof detail, "the title is '%s', not '%s'", now, wanted);
  fail(step, detail);
}

static BOOL CALLBACK find_window(HWND window, LPARAM unused) {
  (void)unused;
  DWORD process = 0;
  WCHAR name[64];
  GetWindowThreadProcessId(window, &process);
  if (process == app_process && IsWindowVisible(window) &&
      GetClassNameW(window, name, 64) && !wcscmp(name, L"ZiranWindow")) {
    app = window;
    return FALSE;
  }
  return TRUE;
}

/* The menu that the app shows, or NULL after MILLISECONDS. */
static HWND find_menu(int milliseconds) {
  for (DWORD end = GetTickCount() + (DWORD)milliseconds; GetTickCount() < end;
       pump(50)) {
    for (HWND menu = FindWindowExW(NULL, NULL, L"#32768", NULL); menu;
         menu = FindWindowExW(NULL, menu, L"#32768", NULL)) {
      DWORD process = 0;
      GetWindowThreadProcessId(menu, &process);
      if (process == app_process && IsWindowVisible(menu)) {
        return menu;
      }
    }
  }
  return NULL;
}

/* A right click at the layout units X and Y of the window, which is 320 units wide. */
static void right_click(int x, int y) {
  LPARAM at = MAKELPARAM(MulDiv(x, app_width, 320), MulDiv(y, app_width, 320));
  PostMessageW(app, WM_MOUSEMOVE, 0, at);
  PostMessageW(app, WM_RBUTTONDOWN, MK_RBUTTON, at);
  PostMessageW(app, WM_RBUTTONUP, 0, at);
}

/* The menu window and its items. */
static HWND menu;
static HMENU items;
static BOOL wine, opaque_menu;

enum { FIELD_UNDO = 0, FIELD_DELETE = 5, FIELD_ALL = 7 };

/* Sample the blue highlight across both words in the private Wine client. */
static void selection(const char *step, int y, BOOL selected) {
  if (!wine) {
    return;
  }
  int left, right;
  DWORD start = GetTickCount();
  do {
    left = right = 0;
    HDC dc = GetDC(app);
    for (int x = 10; x < 90; x++) {
      COLORREF color =
          GetPixel(dc, MulDiv(x, app_width, 320), MulDiv(y, app_width, 320));
      if (color == CLR_INVALID) {
        ReleaseDC(app, dc);
        fail(step, "cannot read client pixels");
      }
      if (GetBValue(color) > GetRValue(color) + 30) {
        if (x < 40) {
          left++;
        } else if (x >= 55) {
          right++;
        }
      }
    }
    ReleaseDC(app, dc);
    if (!selected || (left >= 8 && right >= 8)) {
      break;
    }
    pump(50);
  } while (GetTickCount() - start < 5000);
  printf("%s: highlighted pixels left=%d right=%d\n", step, left, right);
  if (selected ? (left < 8 || right < 8) : (left || right)) {
    fail(step, "unexpected selection");
  }
}

/* Opens the menu with a right click and compares its items with WANTED: one per line,
 * "-" before an item greyed out, "+" before one that is not, "?" either way, and "/"
 * for a separator. The keys after a tab are left out. */
static void open_menu(const char *step, int x, int y, const char *wanted) {
  right_click(x, y);
  menu = find_menu(5000);
  items = menu ? (HMENU)SendMessageW(menu, MN_GETHMENU, 0, 0) : NULL;
  if (!items) {
    fail(step, "no menu");
  }
  /* Wine keeps the menu item table in the process that owns the popup. */
  opaque_menu = wine && GetMenuItemCount(items) <= 0;
  if (opaque_menu) {
    printf("%s: popup visible (Wine)\n", step);
    return;
  }
  char found[512] = "";
  for (int i = 0; i < GetMenuItemCount(items); i++) {
    UINT state = GetMenuState(items, (UINT)i, MF_BYPOSITION);
    WCHAR label[64] = L"";
    GetMenuStringW(items, (UINT)i, label, 64, MF_BYPOSITION);
    WCHAR *tab = wcschr(label, L'\t');
    if (tab) {
      *tab = 0;
    }
    char text[128], line[160];
    WideCharToMultiByte(CP_UTF8, 0, label, -1, text, sizeof text, NULL, NULL);
    snprintf(line, sizeof line, "%s%s\n",
             state & MF_SEPARATOR ? "/"
             : state & MF_GRAYED  ? "-"
                                  : "+",
             state & MF_SEPARATOR ? "" : text);
    strncat(found, line, sizeof found - strlen(found) - 1);
  }
  const char *a = found, *b = wanted;
  for (; *a && *b; a++, b++) {
    if (*b == '?' && (*a == '+' || *a == '-')) {
      continue;
    }
    if (*a != *b) {
      break;
    }
  }
  if (*a || *b) {
    char detail[1200];
    snprintf(detail, sizeof detail, "the menu holds\n%swanted\n%s", found, wanted);
    PostMessageW(menu, WM_KEYDOWN, VK_ESCAPE, 0);
    fail(step, detail);
  }
  printf("%s: menu as wanted\n", step);
}

/* Moves to item ITEM with posted keys and chooses it with Enter, or closes the menu
 * with Escape where ITEM is -1. */
static void choose(const char *step, int item) {
  if (opaque_menu && item >= 0) {
    /* Select all is last in either menu. Delete precedes it across a separator. */
    PostMessageW(menu, WM_KEYDOWN, item == FIELD_UNDO ? VK_HOME : VK_END, 0);
    pump(100);
    if (item == FIELD_DELETE) {
      PostMessageW(menu, WM_KEYDOWN, VK_UP, 0);
      pump(100);
    }
  } else {
    for (int i = 0; item >= 0 && i < 16 &&
                    !(GetMenuState(items, (UINT)item, MF_BYPOSITION) & MF_HILITE);
         i++) {
      PostMessageW(menu, WM_KEYDOWN, VK_UP, 0);
      pump(100);
    }
    if (item >= 0 && !(GetMenuState(items, (UINT)item, MF_BYPOSITION) & MF_HILITE)) {
      fail(step, "the Up key does not reach the item");
    }
  }
  PostMessageW(menu, WM_KEYDOWN, item >= 0 ? VK_RETURN : VK_ESCAPE, 0);
  for (DWORD end = GetTickCount() + 5000; GetTickCount() < end; pump(50)) {
    if (!IsWindowVisible(menu)) {
      pump(300);
      return;
    }
  }
  fail(step, "the menu stays open");
}

int wmain(int argc, wchar_t **argv) {
  /* Pixels as the window has them, at any display scale. */
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  if (argc != 3) {
    fprintf(stderr, "usage: menu.exe <ziran-run.exe> <menu.zx>\n");
    return 64;
  }
  wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != NULL;
  wchar_t command[2048];
  _snwprintf(command, 2048, L"\"%ls\" \"%ls\"", argv[1], argv[2]);
  command[2047] = 0;
  STARTUPINFOW start = {.cb = sizeof start};
  PROCESS_INFORMATION process;
  if (!CreateProcessW(NULL, command, NULL, NULL, FALSE, 0, NULL, NULL, &start,
                      &process)) {
    fail("start", "CreateProcessW failed");
  }
  app_process = process.dwProcessId;
  for (DWORD end = GetTickCount() + 60000; !app && GetTickCount() < end; pump(100)) {
    EnumWindows(find_window, 0);
    if (WaitForSingleObject(process.hProcess, 0) == WAIT_OBJECT_0) {
      fail("start", "the app ended without a window");
    }
  }
  if (!app) {
    fail("start", "no window");
  }
  wait_title("start", "value: one two");
  RECT client;
  GetClientRect(app, &client);
  app_width = client.right > 0 ? client.right : 320;
  pump(500);

  right_click(300, 140);
  if (find_menu(1000)) {
    fail("empty space", "a menu");
  }
  printf("empty space: no menu\n");

  selection("field", 20, FALSE);

  open_menu("field", 20, 20,
            "-Undo\n/\n-Cut\n-Copy\n?Paste\n-Delete\n/\n+Select all\n");
  choose("field", FIELD_ALL);
  wait_title("Select all", "value: one two");
  selection("field Select all", 20, TRUE);
  open_menu("all of the field", 20, 20,
            "-Undo\n/\n+Cut\n+Copy\n?Paste\n+Delete\n/\n+Select all\n");
  choose("all of the field", FIELD_DELETE);
  wait_title("Delete", "value: ");
  open_menu("empty field", 20, 20,
            "+Undo\n/\n-Cut\n-Copy\n?Paste\n-Delete\n/\n-Select all\n");
  choose("empty field", FIELD_UNDO);
  wait_title("Undo", "value: one two");
  printf("Delete and Undo: done\n");
  selection("text", 60, FALSE);
  open_menu("text", 20, 60, "-Copy\n+Select all\n");
  choose("text", 1);
  selection("text Select all", 60, TRUE);
  open_menu("selected text", 20, 60, "+Copy\n+Select all\n");
  choose("selected text", -1);

  PostMessageW(app, WM_CLOSE, 0, 0);
  if (WaitForSingleObject(process.hProcess, 10000) != WAIT_OBJECT_0) {
    TerminateProcess(process.hProcess, 1);
    fail("close", "the app ignored WM_CLOSE");
  }
  puts("PASS menus of a right click");
  return 0;
}
