/* Headless GUI driver for the Windows counter fixture (Wine or Windows).
 *
 * One driver run covers one app flavor: it spawns the app, waits for its
 * window by process and title, then walks the fixture's scripted checks —
 * click +1 twice, a click outside the button, a resize, a cover/uncover
 * round trip, a press that holds the mouse until its release, a maximize
 * that holds across a re-render and its restore, and a clean close —
 * printing one progress marker per line so tests/windows/gui.py can
 * capture pixels between steps. All input is
 * posted as window messages, so no real pointer ever moves. The app path
 * goes straight to CreateProcessW and is passed as a Windows path (Z:/...
 * under Wine). */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static HWND app_window;
static int app_width, app_height, resize_width, resize_height;
static int click_x, click_y, outside_x, outside_y;
static WCHAR expect_title[128];

static void fail(const char *message) {
  fprintf(stderr, "gui: %s (GetLastError=%lu)\n", message,
          (unsigned long)GetLastError());
  exit(2);
}

static void emit(const char *marker, const char *detail) {
  printf("%s%s%s\n", marker, detail ? " " : "", detail ? detail : "");
  fflush(stdout);
}

static void pump(int milliseconds) {
  DWORD end = GetTickCount() + (DWORD)milliseconds;
  MSG message;
  while (GetTickCount() < end) {
    while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
    Sleep(10);
  }
}

static BOOL CALLBACK find_app_window(HWND window, LPARAM context) {
  DWORD pid = 0;
  GetWindowThreadProcessId(window, &pid);
  if (pid != (DWORD)context || !IsWindowVisible(window)) {
    return TRUE;
  }
  WCHAR title[128];
  if (GetWindowTextW(window, title, 128) <= 0 ||
      wcsncmp(title, expect_title, wcslen(expect_title)) != 0) {
    return TRUE;
  }
  app_window = window;
  return FALSE;
}

static void window_title(HWND window, char *out, size_t size) {
  WCHAR wide[128];
  int length = GetWindowTextW(window, wide, 128);
  if (length < 0) {
    length = 0;
  }
  wide[length] = 0;
  size_t used = 0;
  for (int i = 0; i < length && used + 4 < size; i++) {
    /* The fixture titles are ASCII; anything wider goes to '?'. */
    out[used++] = wide[i] < 0x80 ? (char)wide[i] : '?';
  }
  out[used] = 0;
}

/* Waits until the app window's title equals `wanted`, or exits. */
static void wait_title(HWND window, const char *wanted, int milliseconds) {
  DWORD end = GetTickCount() + (DWORD)milliseconds;
  char title[128];
  while (GetTickCount() < end) {
    window_title(window, title, sizeof title);
    if (!strcmp(title, wanted)) {
      return;
    }
    pump(60);
  }
  fprintf(stderr, "gui: title stayed '%s', wanted '%s'\n", title, wanted);
  exit(3);
}

static void post_click(HWND window, int x, int y) {
  LPARAM at = MAKELPARAM((SHORT)x, (SHORT)y);
  PostMessageW(window, WM_MOUSEMOVE, 0, at);
  PostMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, at);
  PostMessageW(window, WM_LBUTTONUP, 0, at);
}

/* A press holds the mouse until its release, so that a drag leaving the window still
 * reaches it, as in browsers. */
static void capture_round(HWND app, int x, int y) {
  DWORD thread = GetWindowThreadProcessId(app, NULL);
  LPARAM at = MAKELPARAM((SHORT)x, (SHORT)y);
  GUITHREADINFO info = {.cbSize = sizeof info};
  PostMessageW(app, WM_LBUTTONDOWN, MK_LBUTTON, at);
  pump(400);
  HWND held = GetGUIThreadInfo(thread, &info) ? info.hwndCapture : NULL;
  PostMessageW(app, WM_LBUTTONUP, 0, at);
  pump(400);
  HWND kept = GetGUIThreadInfo(thread, &info) ? info.hwndCapture : NULL;
  if (held != app || kept) {
    fprintf(stderr, "gui: a press %s the mouse, its release %s it\n",
            held == app ? "captured" : "did not capture", kept ? "kept" : "freed");
    exit(9);
  }
  emit("captured", NULL);
}

static LRESULT CALLBACK overlay_proc(HWND window, UINT message, WPARAM w, LPARAM l) {
  return DefWindowProcW(window, message, w, l);
}

/* A solid popup that fully covers the app window for the redraw check. */
static void cover_round(HWND app) {
  RECT rect;
  if (!GetWindowRect(app, &rect)) {
    fail("GetWindowRect");
  }
  WNDCLASSW overlay_class = {0};
  overlay_class.lpfnWndProc = overlay_proc;
  overlay_class.hInstance = GetModuleHandleW(NULL);
  overlay_class.hbrBackground = CreateSolidBrush(RGB(255, 0, 255));
  overlay_class.lpszClassName = L"ziran-gui-cover";
  if (!RegisterClassW(&overlay_class)) {
    fail("RegisterClassW");
  }
  HWND overlay = CreateWindowExW(WS_EX_TOPMOST, L"ziran-gui-cover", L"cover",
                                 WS_POPUP | WS_VISIBLE, rect.left, rect.top,
                                 rect.right - rect.left, rect.bottom - rect.top, NULL,
                                 NULL, overlay_class.hInstance, NULL);
  if (!overlay) {
    fail("CreateWindowExW overlay");
  }
  pump(700);
  DestroyWindow(overlay);
  UnregisterClassW(L"ziran-gui-cover", overlay_class.hInstance);
  pump(900);
}

static void client_on_screen(HWND window, RECT *client) {
  GetClientRect(window, client);
  MapWindowPoints(window, NULL, (POINT *)client, 2);
}

/* A maximized client spans the work area of its monitor below the title bar;
 * the frame's borders hang outside it. Both are read in device pixels: the
 * scaled coordinates of a driver unaware of the display scale round apart. */
static void check_maximized(HWND window, const char *marker) {
  DPI_AWARENESS_CONTEXT awareness =
      SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  MONITORINFO monitor = {.cbSize = sizeof monitor};
  if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) {
    fail("GetMonitorInfoW");
  }
  RECT work = monitor.rcWork, client;
  client_on_screen(window, &client);
  char detail[160];
  snprintf(detail, sizeof detail, "client %ld,%ld-%ld,%ld work %ld,%ld-%ld,%ld",
           (long)client.left, (long)client.top, (long)client.right, (long)client.bottom,
           (long)work.left, (long)work.top, (long)work.right, (long)work.bottom);
  SetThreadDpiAwarenessContext(awareness);
  if (!IsZoomed(window) || client.left != work.left || client.right != work.right ||
      client.bottom != work.bottom || client.top < work.top ||
      client.top >= work.top + 100) {
    fprintf(stderr, "gui: %s window does not fill the work area: %s%s\n", marker,
            detail, IsZoomed(window) ? "" : " (not maximized)");
    exit(8);
  }
  emit(marker, detail);
}

/* The maximize box is what the button, a title-bar double-click and Win+Up
 * need; all of them end in SC_MAXIMIZE. The frames laid out after the state
 * change and after the resize, and a re-render after a click, must leave the
 * window filling the work area; restoring returns to the size it had. */
static void maximize_round(HWND app) {
  if (!(GetWindowLongW(app, GWL_STYLE) & WS_MAXIMIZEBOX)) {
    fprintf(stderr, "gui: the maximizable window has no maximize box\n");
    exit(8);
  }
  RECT before, after;
  GetWindowRect(app, &before);
  PostMessageW(app, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
  pump(1200);
  check_maximized(app, "maximized");
  post_click(app, click_x, click_y);
  wait_title(app, "count: 3", 5000);
  pump(600);
  check_maximized(app, "rerendered");
  PostMessageW(app, WM_SYSCOMMAND, SC_RESTORE, 0);
  pump(1200);
  GetWindowRect(app, &after);
  char detail[128];
  snprintf(detail, sizeof detail, "%ld,%ld %ldx%ld", (long)after.left, (long)after.top,
           (long)(after.right - after.left), (long)(after.bottom - after.top));
  if (IsZoomed(app) || after.right - after.left != before.right - before.left ||
      after.bottom - after.top != before.bottom - before.top) {
    fprintf(stderr, "gui: restored to %s, wanted %ldx%ld\n", detail,
            (long)(before.right - before.left), (long)(before.bottom - before.top));
    exit(8);
  }
  emit("restored", detail);
}

int wmain(int argc, wchar_t **argv) {
  if (argc < 10) {
    fprintf(stderr, "usage: gui.exe <initW> <initH> <resizeW> <resizeH> <clickX> "
                    "<clickY> <outX> <outY> <app.exe> [args...]\n");
    return 64;
  }
  app_width = _wtoi(argv[1]);
  app_height = _wtoi(argv[2]);
  resize_width = _wtoi(argv[3]);
  resize_height = _wtoi(argv[4]);
  click_x = _wtoi(argv[5]);
  click_y = _wtoi(argv[6]);
  outside_x = _wtoi(argv[7]);
  outside_y = _wtoi(argv[8]);
  MultiByteToWideChar(CP_UTF8, 0, "count: 0", -1, expect_title, 128);

  wchar_t command[2048] = {0};
  size_t used = 0;
  for (int i = 9; i < argc && used + wcslen(argv[i]) + 2 < 2048; i++) {
    if (i > 9) {
      command[used++] = L' ';
    }
    wcsncpy(command + used, argv[i], wcslen(argv[i]));
    used += wcslen(argv[i]);
  }
  command[used] = 0;

  STARTUPINFOW start = {.cb = sizeof start};
  PROCESS_INFORMATION process;
  if (!CreateProcessW(NULL, command, NULL, NULL, FALSE, 0, NULL, NULL, &start,
                      &process)) {
    fail("CreateProcessW");
  }

  /* Wait for the app window by process and initial title. */
  DWORD end = GetTickCount() + 20000;
  while (GetTickCount() < end) {
    app_window = NULL;
    EnumWindows(find_app_window, (LPARAM)process.dwProcessId);
    if (app_window) {
      break;
    }
    if (WaitForSingleObject(process.hProcess, 0) == WAIT_OBJECT_0) {
      fprintf(stderr, "gui: app exited before opening a window\n");
      return 4;
    }
    pump(80);
  }
  if (!app_window) {
    fprintf(stderr, "gui: no window titled 'count: 0' appeared\n");
    return 5;
  }

  /* Fix the window at (40,40) so captures land at known screen coords. */
  if (!SetWindowPos(app_window, NULL, 40, 40, app_width, app_height, SWP_NOZORDER)) {
    fail("SetWindowPos");
  }
  RECT rect, client;
  GetWindowRect(app_window, &rect);
  GetClientRect(app_window, &client);
  POINT origin = {client.left, client.top};
  ClientToScreen(app_window, &origin);
  char detail[128];
  snprintf(detail, sizeof detail, "%ld,%ld %ldx%ld", (long)rect.left, (long)rect.top,
           (long)(rect.right - rect.left), (long)(rect.bottom - rect.top));
  emit("ready", detail);
  snprintf(detail, sizeof detail, "%ld,%ld %ldx%ld", (long)origin.x, (long)origin.y,
           (long)(client.right - client.left), (long)(client.bottom - client.top));
  emit("client", detail);
  pump(800);

  post_click(app_window, click_x, click_y);
  wait_title(app_window, "count: 1", 5000);
  emit("count1", NULL);
  post_click(app_window, click_x, click_y);
  wait_title(app_window, "count: 2", 5000);
  emit("count2", NULL);

  post_click(app_window, outside_x, outside_y);
  pump(800);
  char title[128];
  window_title(app_window, title, sizeof title);
  if (strcmp(title, "count: 2")) {
    fprintf(stderr, "gui: outside click advanced the counter to '%s'\n", title);
    return 6;
  }
  emit("outside", NULL);

  if (!SetWindowPos(app_window, NULL, 40, 40, resize_width, resize_height,
                    SWP_NOZORDER)) {
    fail("SetWindowPos resize");
  }
  pump(900);
  GetClientRect(app_window, &client);
  origin.x = client.left;
  origin.y = client.top;
  ClientToScreen(app_window, &origin);
  snprintf(detail, sizeof detail, "%ld,%ld %ldx%ld", (long)origin.x, (long)origin.y,
           (long)(client.right - client.left), (long)(client.bottom - client.top));
  emit("client", detail);
  emit("resized", NULL);
  /* The harness captures content between this marker and the cover, and
   * again between "exposed" and the close; hold each window open so the
   * captures never race the next driver step or WM_CLOSE. */
  pump(1200);

  cover_round(app_window);
  emit("exposed", NULL);
  pump(1200);

  capture_round(app_window, outside_x, outside_y);
  maximize_round(app_window);

  PostMessageW(app_window, WM_CLOSE, 0, 0);
  if (WaitForSingleObject(process.hProcess, 10000) != WAIT_OBJECT_0) {
    fprintf(stderr, "gui: the app ignored WM_CLOSE\n");
    TerminateProcess(process.hProcess, 1);
    return 7;
  }
  DWORD exit_code = 0;
  GetExitCodeProcess(process.hProcess, &exit_code);
  snprintf(detail, sizeof detail, "%lu", (unsigned long)exit_code);
  emit("exit", detail);
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return 0;
}
