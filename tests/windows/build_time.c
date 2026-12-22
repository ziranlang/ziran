/* Stands in for GCC or Clang in tests/windows/build_time.py: it runs the real one with
 * the same arguments and writes the time and the arguments to a file. The objects and
 * headers of a build are gone afterwards, so it also keeps a copy of them. */
#include <windows.h>
#include <stdio.h>
#include <wchar.h>

static void copy_input(const wchar_t *file, const wchar_t *folder) {
  const wchar_t *dot = wcsrchr(file, L'.'), *name = file;
  if (!dot || (wcscmp(dot, L".o") && wcscmp(dot, L".h") && wcscmp(dot, L".ll"))) {
    return;
  }
  for (const wchar_t *c = file; *c; c++) {
    if (*c == L'/' || *c == L'\\') {
      name = c + 1;
    }
  }
  wchar_t copy[1024];
  swprintf(copy, 1024, L"%ls\\%ls", folder, name);
  CopyFileW(file, copy, FALSE);
}

int wmain(int argc, wchar_t **argv) {
  const wchar_t *folder = _wgetenv(L"TIME_FOLDER");
  int clang = wcsstr(argv[0], L"time-clang") != NULL;
  const wchar_t *tool = _wgetenv(clang ? L"TIME_CLANG" : L"TIME_GCC");
  const wchar_t *rest = GetCommandLineW();
  static wchar_t line[32768];
  if (!folder || !tool) {
    return 90;
  }
  wchar_t end = *rest == L'"' ? L'"' : L' ';
  for (rest++; *rest && *rest != end; rest++) {
  }
  rest += *rest == L'"';
  if (swprintf(line, 32768, L"\"%ls\"%ls", tool, rest) < 0) {
    return 91;
  }
  STARTUPINFOW startup = {.cb = sizeof startup};
  PROCESS_INFORMATION process;
  LARGE_INTEGER unit, start, stop;
  QueryPerformanceFrequency(&unit);
  QueryPerformanceCounter(&start);
  if (!CreateProcessW(tool, line, NULL, NULL, TRUE, 0, NULL, NULL, &startup,
                      &process)) {
    return 92;
  }
  DWORD code;
  WaitForSingleObject(process.hProcess, INFINITE);
  GetExitCodeProcess(process.hProcess, &code);
  QueryPerformanceCounter(&stop);
  wchar_t path[1024];
  swprintf(path, 1024, L"%ls\\%ls.txt", folder, clang ? L"clang" : L"gcc");
  FILE *log = _wfopen(path, L"w, ccs=UTF-8");
  if (!log) {
    return 93;
  }
  fwprintf(log, L"%.3f\n", (double)(stop.QuadPart - start.QuadPart) / unit.QuadPart);
  for (int i = 1; i < argc; i++) {
    fwprintf(log, L"%ls\n", argv[i]);
    copy_input(argv[i], folder);
  }
  fclose(log);
  return (int)code;
}
