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

static const WCHAR *const fixture = L"Software\\ZiranMediaTest\\Personalize";

static void set_dword(DWORD value) {
  HKEY key;
  RegCreateKeyExW(HKEY_CURRENT_USER, fixture, 0, NULL, 0, KEY_SET_VALUE, NULL, &key,
                  NULL);
  RegSetValueExW(key, L"AppsUseLightTheme", 0, REG_DWORD, (const BYTE *)&value,
                 sizeof value);
  RegCloseKey(key);
}

static void set_text(const WCHAR *value) {
  HKEY key;
  RegCreateKeyExW(HKEY_CURRENT_USER, fixture, 0, NULL, 0, KEY_SET_VALUE, NULL, &key,
                  NULL);
  RegSetValueExW(key, L"AppsUseLightTheme", 0, REG_SZ, (const BYTE *)value,
                 (DWORD)((wcslen(value) + 1) * sizeof *value));
  RegCloseKey(key);
}

static void remove_fixture(void) {
  RegDeleteKeyW(HKEY_CURRENT_USER, fixture);
  RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\ZiranMediaTest");
}

int main(void) {
  remove_fixture();
  CHECK(!zx_windows_prefers_dark(fixture), "a missing key is light");
  set_dword(1);
  CHECK(!zx_windows_prefers_dark(fixture), "AppsUseLightTheme 1 is light");
  set_dword(0);
  CHECK(zx_windows_prefers_dark(fixture), "AppsUseLightTheme 0 is dark");
  set_dword(1);
  CHECK(!zx_windows_prefers_dark(fixture), "the reader follows a change back to light");
  set_text(L"0");
  CHECK(!zx_windows_prefers_dark(fixture), "a value that is not a DWORD is light");
  remove_fixture();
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
