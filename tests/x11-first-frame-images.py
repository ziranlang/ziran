#!/usr/bin/env python3
"""Render first-frame packaged artwork and gate a later asynchronous decode."""
import os
from pathlib import Path
import shlex
import subprocess

root = Path(__file__).resolve().parents[1]
output = root / 'build/x11-first-frame-images'
output.parent.mkdir(exist_ok=True)
packages = ['gdk-pixbuf-2.0', 'libpng', 'libwebp', 'egl', 'glesv2']
flags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', '--libs', *packages], text=True))
subprocess.run(['cc', '-std=gnu11', '-O2', '-Wall', '-Wextra', '-Isrc',
                '-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections',
                'tests/x11-first-frame-images.c', 'src/platform/x11/images.c',
                'src/platform/gpu/scene.c', 'src/ui/glide.c', 'src/platform/gpu/pictures.c',
                'src/platform/gpu/renderer.c',
                'src/ui/css/gradient.c', 'src/ui/css/border.c',
                'src/ui/css/background.c', 'src/ui/masks.c',
                'src/runtime/threading.c', '-o', str(output), *flags, '-lm', '-pthread'],
               cwd=root, check=True)
env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0', EGL_PLATFORM='surfaceless',
           LIBGL_ALWAYS_SOFTWARE='1')
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    env.pop(key, None)
subprocess.run([str(output)], cwd=root, env=env, check=True, timeout=15)
