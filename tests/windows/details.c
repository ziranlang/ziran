/* Print what Windows itself reads from a program's resources: the texts and numbers
 * under Properties, and the size and middle color of each icon. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

static void print(const wchar_t *text) {
  char utf8[4096];
  WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, sizeof utf8, NULL, NULL);
  fputs(utf8, stdout);
}

static int details(const wchar_t *program) {
  DWORD size = GetFileVersionInfoSizeW(program, NULL);
  if (!size) {
    puts("no details");
    return 0;
  }
  void *info = malloc(size), *found;
  UINT length;
  VS_FIXEDFILEINFO *fixed;
  WORD(*language)[2];
  if (!info || !GetFileVersionInfoW(program, 0, size, info) ||
      !VerQueryValueW(info, L"\\", (void **)&fixed, &length) ||
      !VerQueryValueW(info, L"\\VarFileInfo\\Translation", (void **)&language,
                      &length)) {
    return 1;
  }
  printf("numbers=%lu.%lu.%lu.%lu\n", fixed->dwFileVersionMS >> 16,
         fixed->dwFileVersionMS & 0xffff, fixed->dwFileVersionLS >> 16,
         fixed->dwFileVersionLS & 0xffff);
  static const wchar_t *const names[] = {L"CompanyName", L"FileDescription",
                                         L"FileVersion", L"OriginalFilename",
                                         L"ProductName", L"ProductVersion"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    wchar_t query[80];
    swprintf(query, 80, L"\\StringFileInfo\\%04x%04x\\%ls", (*language)[0],
             (*language)[1], names[i]);
    if (VerQueryValueW(info, query, &found, &length)) {
      print(names[i]);
      putchar('=');
      print(found);
      putchar('\n');
    }
  }
  free(info);
  return 0;
}

static BOOL CALLBACK count(HMODULE module, LPCWSTR type, LPWSTR name, LONG_PTR total) {
  (void)module, (void)type, (void)name;
  ++*(int *)total;
  return TRUE;
}

static int icons(const wchar_t *program) {
  HMODULE module = LoadLibraryExW(program, NULL, LOAD_LIBRARY_AS_DATAFILE);
  int total = 0;
  EnumResourceNamesW(module, (LPCWSTR)RT_ICON, count, (LONG_PTR)&total);
  printf("icons=%d\n", total);
  static const int sizes[] = {16, 20, 24, 32, 40, 48, 64, 128, 256};
  for (size_t i = 0; total && i < sizeof sizes / sizeof *sizes; i++) {
    int size = sizes[i];
    HICON icon = LoadImageW(module, MAKEINTRESOURCEW(1), IMAGE_ICON, size, size, 0);
    ICONINFO info;
    BITMAP bitmap;
    if (!icon || !GetIconInfo(icon, &info) ||
        !GetObjectW(info.hbmColor, sizeof bitmap, &bitmap)) {
      printf("no icon of %d pixels\n", size);
      return 1;
    }
    HDC screen = GetDC(NULL), dc = CreateCompatibleDC(screen);
    BITMAPINFO format = {
        {sizeof(BITMAPINFOHEADER), size, -size, 1, 32, 0, 0, 0, 0, 0, 0}, {{0}}};
    void *pixels;
    HBITMAP picture = CreateDIBSection(dc, &format, DIB_RGB_COLORS, &pixels, NULL, 0);
    SelectObject(dc, picture);
    DrawIconEx(dc, 0, 0, icon, size, size, 0, NULL, DI_NORMAL);
    GdiFlush();
    const DWORD *drawn = pixels;
    printf("icon %ldx%ld middle=%06lx corner=%06lx\n", bitmap.bmWidth, bitmap.bmHeight,
           drawn[size / 2 * size + size / 2] & 0xffffff, drawn[0] & 0xffffff);
  }
  return 0;
}

int wmain(int argc, wchar_t **argv) {
  return argc != 2 || details(argv[1]) || icons(argv[1]);
}
