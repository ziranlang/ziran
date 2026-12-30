/* Exercises the Windows readers behind the prefers-color-scheme and
   prefers-reduced-motion media queries. The theme is read from a key that this test
   creates and deletes, so the person's own theme never changes, and the readers for
   the real settings are checked against a direct read of the same sources. */
#include <stdio.h>
#include <string.h>

#include <windows.h>

#include "platform/windows/host.h"

static int failures = 0;

#define CHECK(condition, name)                                                         \
  do {                                                                                 \
    if (condition) {                                                                   \
      printf("ok %s\n", name);                                                         \
    } else {                                                                           \
      printf("FAIL %s\n", name);                                                       \
      failures++;                                                                      \
    }                                                                                  \
  } while (0)

int main(void) {
  WCHAR fixture[96];
  swprintf(fixture, 96, L"Software\\ZiranMediaTest-%lu-%llu", GetCurrentProcessId(),
           (unsigned long long)GetTickCount64());
  HKEY key;
  DWORD disposition;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, fixture, 0, NULL, REG_OPTION_VOLATILE,
                      KEY_SET_VALUE, NULL, &key, &disposition) != ERROR_SUCCESS) {
    return 1;
  }
  if (disposition != REG_CREATED_NEW_KEY) {
    RegCloseKey(key);
    return 1;
  }
  CHECK(!zx_windows_prefers_dark(fixture), "a missing value is light");
  for (DWORD i = 0; i < 3; i++) {
    DWORD light = i != 1;
    CHECK(RegSetValueExW(key, L"AppsUseLightTheme", 0, REG_DWORD, (const BYTE *)&light,
                         sizeof light) == ERROR_SUCCESS,
          "write a test theme");
    CHECK(zx_windows_prefers_dark(fixture) == !light,
          light ? "AppsUseLightTheme 1 is light" : "AppsUseLightTheme 0 is dark");
  }
  CHECK(RegSetValueExW(key, L"AppsUseLightTheme", 0, REG_SZ, (const BYTE *)L"0",
                       sizeof L"0") == ERROR_SUCCESS,
        "write an invalid theme");
  CHECK(!zx_windows_prefers_dark(fixture), "a value that is not a DWORD is light");
  RegCloseKey(key);
  CHECK(RegDeleteKeyW(HKEY_CURRENT_USER, fixture) == ERROR_SUCCESS, "remove test key");
  CHECK(!zx_windows_prefers_dark(fixture), "a removed key is light again");

  /* The real settings, read the long way. */
  DWORD light = 1, size = sizeof light;
  if (RegGetValueW(HKEY_CURRENT_USER,
                   L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                   L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &light,
                   &size) != ERROR_SUCCESS) {
    light = 1;
  }
  CHECK(zx_windows_prefers_dark(NULL) == (light == 0), "the real theme is read");
  BOOL animate = TRUE;
  int reduced =
      SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0) && !animate;
  CHECK(zx_windows_prefers_reduced_motion() == reduced, "the real animation is read");
  printf("desktop: dark %d, reduced motion %d\n", zx_windows_prefers_dark(NULL),
         zx_windows_prefers_reduced_motion());

  puts(failures ? "FAILURES" : "PASSED");
  return failures ? 1 : 0;
}
