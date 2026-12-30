#ifndef ZIRAN_WINDOWS_HOST_H
#define ZIRAN_WINDOWS_HOST_H

#include <stdio.h>
#include <windows.h>

WCHAR *zx_windows_wide(const char *text);
WCHAR *zx_windows_path(const char *path);
char *zx_windows_utf8(const WCHAR *text);
char *zx_windows_appdata(void);
char *zx_windows_clipboard_read(HWND owner);
DWORD zx_windows_clipboard_write(HWND owner, const char *text);
int zx_windows_clipboard_clear(DWORD revision);
char *zx_windows_canonical_path(const char *path);
char *zx_windows_handle_path(HANDLE file);
HANDLE zx_windows_open_directory(const char *path);
HANDLE zx_windows_open_child(HANDLE directory, const char *name, int subfolder,
                             DWORD access, DWORD creation);
int zx_windows_remove_handle(HANDLE file);
int zx_windows_rename_handle(HANDLE file, HANDLE directory, const char *name);
/* Move an open file only if the destination component is still absent. */
int zx_windows_publish_handle(HANDLE file, HANDLE directory, const char *name);
int zx_windows_executable(char *path, size_t size);
void zx_windows_error_log(void);
/* Start of ziran-runw.exe: keeps the error log of a double click. Returns 1
 * when a fatal error should end in zx_windows_error_box (set as zx_before_exit). */
int zx_windows_runner_begin(void);
void zx_windows_error_box(int status);
/* Standard streams for ziran-runw.exe; WINDOW is 1 for a program that opens one. */
void zx_windows_runner_streams(int window);
const void *zx_windows_map_file(const char *path, size_t *size);
/* Addresses for SIZE bytes with no memory behind them, or NULL; commit gives
 * memory to the bytes from FROM up to TO, and 0 when there is none. */
void *zx_windows_reserve(size_t size);
int zx_windows_commit(void *from, void *to);
void zx_windows_release(void *span);
FILE *zx_windows_open_regular(const char *path);
int zx_windows_file_directory(FILE *file);
FILE *zx_windows_open_beneath(int directory, const char *path);
int zx_windows_relative_link(const char *path, char *target, size_t size);
/* Whether apps should draw dark: the Personalize key of the current user holds
 * AppsUseLightTheme as 0. KEY names that key under HKEY_CURRENT_USER, NULL for the real
 * one. A missing key or value is light, as Windows treats it. */
int zx_windows_prefers_dark(const WCHAR *key);
/* Whether the user turned off animation in the client area of windows. */
int zx_windows_prefers_reduced_motion(void);

#endif
