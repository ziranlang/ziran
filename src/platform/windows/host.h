#ifndef ZIRAN_WINDOWS_HOST_H
#define ZIRAN_WINDOWS_HOST_H

#include <stdio.h>
#include <windows.h>

WCHAR *zx_windows_wide(const char *text);
char *zx_windows_utf8(const WCHAR *text);
FILE *zx_windows_open_regular(const char *path);
int zx_windows_relative_link(const char *path, char *target, size_t size);

#endif
