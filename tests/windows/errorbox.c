/* Run from a private fixture directory. Windows gets a separate desktop, Wine
 * already has a private X server. No keyboard or pointer input is needed. */
#include <stdio.h>
#include <windows.h>

static int found;

static BOOL CALLBACK read_control(HWND window, LPARAM unused) {
  (void)unused;
  WCHAR text[4096];
  DWORD_PTR length;
  if (SendMessageTimeoutW(window, WM_GETTEXT, 4096, (LPARAM)text, SMTO_ABORTIFHUNG,
                          1000, &length) &&
      length && wcsstr(text, L"ziran:") && wcsstr(text, L"ziran-runw-errors.log")) {
    found = 1;
  }
  return TRUE;
}

static BOOL CALLBACK dialog(HWND window, LPARAM pid) {
  DWORD owner;
  WCHAR name[64];
  GetWindowThreadProcessId(window, &owner);
  if (owner == (DWORD)pid && GetClassNameW(window, name, 64) &&
      !wcscmp(name, L"#32770") && IsWindowVisible(window)) {
    EnumChildWindows(window, read_control, 0);
    PostMessageW(window, WM_CLOSE, 0, 0);
    if (!found) {
      found = -1;
    }
  }
  return TRUE;
}

static int attempt(HDESK desktop, WCHAR *name, int quiet) {
  STARTUPINFOW info = {
      .cb = sizeof info, .lpDesktop = name, .dwFlags = STARTF_USESTDHANDLES};
  PROCESS_INFORMATION child;
  WCHAR command[] = L"ziran-runw.exe invalid.zx";
  DeleteFileW(L"ziran-runw-errors.log");
  SetEnvironmentVariableW(L"ZIRAN_NO_ERROR_BOX", quiet ? L"1" : NULL);
  found = 0;
  if (!CreateProcessW(L".\\ziran-runw.exe", command, NULL, NULL, FALSE, 0, NULL, NULL,
                      &info, &child)) {
    fprintf(stderr, "CreateProcess failed: %lu\n", GetLastError());
    return 0;
  }
  CloseHandle(child.hThread);
  DWORD code = STILL_ACTIVE;
  for (int i = 0; i < 300; ++i) {
    if (WaitForSingleObject(child.hProcess, 100) == WAIT_OBJECT_0) {
      GetExitCodeProcess(child.hProcess, &code);
      break;
    }
    if (desktop) {
      EnumDesktopWindows(desktop, dialog, child.dwProcessId);
    } else {
      EnumWindows(dialog, child.dwProcessId);
    }
  }
  if (code == STILL_ACTIVE) {
    TerminateProcess(child.hProcess, 3);
    WaitForSingleObject(child.hProcess, 5000);
  }
  CloseHandle(child.hProcess);
  char line[2048];
  FILE *log = fopen("ziran-runw-errors.log", "r");
  int logged = log && fgets(line, sizeof line, log) && strstr(line, "ziran:");
  if (log) {
    fclose(log);
  }
  printf("detached runner quiet=%d dialog=%d logged=%d exit=%lu\n", quiet, found,
         logged, code);
  return code == 1 && found == !quiet && logged;
}

int main(void) {
  WCHAR name[64];
  HDESK desktop = NULL;
  if (!GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version")) {
    swprintf(name, 64, L"ziran-error-box-%lu", GetCurrentProcessId());
    desktop = CreateDesktopW(name, NULL, NULL, 0, GENERIC_ALL, NULL);
    if (!desktop) {
      return 1;
    }
  }
  int ok = attempt(desktop, desktop ? name : NULL, 0) &&
           attempt(desktop, desktop ? name : NULL, 1);
  if (desktop) {
    CloseDesktop(desktop);
  }
  return !ok;
}
