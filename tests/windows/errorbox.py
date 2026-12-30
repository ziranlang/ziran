"""The windowless runner shows a box for a fatal error, but only when nobody
could read it otherwise.

A double click starts ziran-runw.exe without standard streams. The test does the
same through CreateProcess, on a desktop of its own so that nothing appears on
the screen of whoever runs the suite, and reads the text of the box from there.
"""
import ctypes
import os
import shutil
import time
from ctypes import wintypes
from pathlib import Path

CREATE_UNICODE_ENVIRONMENT = 0x400
GENERIC_ALL = 0x10000000
WM_CLOSE = 0x10
STILL_ACTIVE = 259

user32 = ctypes.WinDLL('user32', use_last_error=True)
kernel32 = ctypes.WinDLL('kernel32', use_last_error=True)


class STARTUPINFO(ctypes.Structure):
    _fields_ = [('cb', wintypes.DWORD), ('lpReserved', wintypes.LPWSTR),
                ('lpDesktop', wintypes.LPWSTR), ('lpTitle', wintypes.LPWSTR),
                ('dwX', wintypes.DWORD), ('dwY', wintypes.DWORD),
                ('dwXSize', wintypes.DWORD), ('dwYSize', wintypes.DWORD),
                ('dwXCountChars', wintypes.DWORD), ('dwYCountChars', wintypes.DWORD),
                ('dwFillAttribute', wintypes.DWORD), ('dwFlags', wintypes.DWORD),
                ('wShowWindow', wintypes.WORD), ('cbReserved2', wintypes.WORD),
                ('lpReserved2', ctypes.c_void_p), ('hStdInput', wintypes.HANDLE),
                ('hStdOutput', wintypes.HANDLE), ('hStdError', wintypes.HANDLE)]


class PROCESS_INFORMATION(ctypes.Structure):
    _fields_ = [('hProcess', wintypes.HANDLE), ('hThread', wintypes.HANDLE),
                ('dwProcessId', wintypes.DWORD), ('dwThreadId', wintypes.DWORD)]


WNDENUMPROC = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
user32.CreateDesktopW.restype = wintypes.HANDLE
user32.CreateDesktopW.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR, wintypes.LPVOID,
                                  wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID]
user32.CloseDesktop.argtypes = [wintypes.HANDLE]
user32.EnumDesktopWindows.argtypes = [wintypes.HANDLE, WNDENUMPROC, wintypes.LPARAM]
user32.EnumChildWindows.argtypes = [wintypes.HWND, WNDENUMPROC, wintypes.LPARAM]
user32.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
user32.GetWindowTextW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
user32.GetClassNameW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
user32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
kernel32.CreateProcessW.argtypes = [
    wintypes.LPCWSTR, wintypes.LPWSTR, wintypes.LPVOID, wintypes.LPVOID, wintypes.BOOL,
    wintypes.DWORD, wintypes.LPVOID, wintypes.LPCWSTR, ctypes.POINTER(STARTUPINFO),
    ctypes.POINTER(PROCESS_INFORMATION)]
kernel32.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
kernel32.GetExitCodeProcess.argtypes = [wintypes.HANDLE, ctypes.POINTER(wintypes.DWORD)]
kernel32.TerminateProcess.argtypes = [wintypes.HANDLE, wintypes.UINT]
kernel32.CloseHandle.argtypes = [wintypes.HANDLE]


def text_of(window):
    buffer = ctypes.create_unicode_buffer(4096)
    user32.GetWindowTextW(window, buffer, len(buffer))
    return buffer.value


def boxes(desktop, pid):
    """Dialogs of the process on the desktop, as (window, all their text)."""
    found = []

    @WNDENUMPROC
    def top(window, _):
        owner = wintypes.DWORD()
        user32.GetWindowThreadProcessId(window, ctypes.byref(owner))
        name = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(window, name, len(name))
        if owner.value == pid and name.value == '#32770':
            parts = [text_of(window)]

            @WNDENUMPROC
            def child(item, _):
                parts.append(text_of(item))
                return True

            user32.EnumChildWindows(window, child, 0)
            found.append((window, '\n'.join(parts)))
        return True

    user32.EnumDesktopWindows(desktop, top, 0)
    return found


def start_detached(exe, image, desktop_name, environment):
    """Starts EXE as Explorer would: no console, no standard streams."""
    info = STARTUPINFO()
    info.cb = ctypes.sizeof(info)
    info.lpDesktop = desktop_name
    process = PROCESS_INFORMATION()
    block = ''.join(f'{key}={value}\0' for key, value in environment.items()) + '\0'
    command = ctypes.create_unicode_buffer(f'"{exe}" "{image}"')
    if not kernel32.CreateProcessW(str(exe), command, None, None, False,
                                   CREATE_UNICODE_ENVIRONMENT,
                                   ctypes.create_unicode_buffer(block), str(exe.parent),
                                   ctypes.byref(info), ctypes.byref(process)):
        raise ctypes.WinError(ctypes.get_last_error())
    kernel32.CloseHandle(process.hThread)
    return process.hProcess, process.dwProcessId


def exit_code(process, seconds):
    if kernel32.WaitForSingleObject(process, int(seconds * 1000)) != 0:
        return None
    code = wintypes.DWORD()
    kernel32.GetExitCodeProcess(process, ctypes.byref(code))
    return code.value


def run_error_box_tests(build_dir, work, invalid):
    """INVALID is a file that is not a ZX image: the runner fails before it
    loads anything, the earliest failure there is."""
    folder = work / 'error box'
    folder.mkdir()
    exe = folder / 'ziran-runw.exe'
    shutil.copyfile(build_dir / 'ziran-runw.exe', exe)
    for library in build_dir.glob('*.dll'):
        shutil.copyfile(library, folder / library.name)
    log = folder / 'ziran-runw-errors.log'
    environment = {key: value for key, value in os.environ.items()
                   if key != 'ZIRAN_NO_ERROR_BOX'}

    def attempt(name, extra):
        desktop_name = f'ziran-error-box-{os.getpid()}-{name}'
        desktop = user32.CreateDesktopW(desktop_name, None, None, 0, GENERIC_ALL, None)
        assert desktop, ctypes.WinError(ctypes.get_last_error())
        process = None
        try:
            if log.exists():
                log.unlink()
            process, pid = start_detached(exe, invalid, desktop_name, environment | extra)
            seen, end = [], time.monotonic() + 30
            while time.monotonic() < end and exit_code(process, 0.2) is None:
                seen = boxes(desktop, pid)
                if seen:
                    break
            texts = [text for _, text in seen]
            for window, _ in seen:
                user32.PostMessageW(window, WM_CLOSE, 0, 0)
            code = exit_code(process, 30)
            assert code is not None, 'the runner did not exit'
            return texts, code
        finally:
            if process is not None:
                kernel32.TerminateProcess(process, 3)
                kernel32.CloseHandle(process)
            user32.CloseDesktop(desktop)

    # A double click on a program that cannot start: one box with the error
    # and the log path, then exit status 1; the log has the same error.
    texts, code = attempt('box', {})
    assert code == 1, code
    assert len(texts) == 1, texts
    assert 'ziran:' in texts[0] and str(log) in texts[0], texts[0]
    assert 'ziran:' in log.read_text(encoding='utf-8')
    # The same start with the switch for unattended runs: no box, same log.
    texts, code = attempt('quiet', {'ZIRAN_NO_ERROR_BOX': '1'})
    assert code == 1 and not texts, (code, texts)
    assert 'ziran:' in log.read_text(encoding='utf-8')
    print('Windows runner error box: shown for a detached start, not with the switch')
