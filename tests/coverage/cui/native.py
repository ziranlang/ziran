"""Exercise the portable engine and pinned desktop renderer implementations."""
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time

here = Path(__file__).resolve().parent
module = here.parents[2] / 'modules/cui'
sources = json.loads((module / 'native.json').read_text())['sources']
reference = json.loads((here / 'inventory.json').read_text())
for source in reference['sources'][1:]:
    header = module / 'upstream/include/cui' / source['name']
    if sha256(header.read_bytes()).hexdigest() != source['sha256']:
        raise ValueError(f'Changed public CUI header: {header.name}')
icons = [row['name'] for row in reference['features'] if row['category'] == 'cui_icons.h']
if not icons or not all(re.fullmatch('CUI_ICON_[A-Z0-9_]+', name) for name in icons):
    raise ValueError('Invalid CUI icon inventory')

with tempfile.TemporaryDirectory(prefix='cui-native-') as scratch:
    directory = Path(scratch)
    (directory / 'icon-list.inc').write_text(''.join(f'{{"{name}", {name}}},\n' for name in icons))
    units = [here / name for name in ('behavior.c', 'editing.c', 'interaction.c', 'layout.c',
             'lifecycle.c', 'palette.c', 'actions.c', 'widgets.c', 'overlays.c', 'drawing.c',
             'calendar.c', 'pickers.c', 'icons.c', 'renderer.c', 'voice.c')]
    probe_count = len(units)
    units.extend(module / name for name in sources if name.startswith('upstream/') or
                 name in ('engine.c', 'actions.c', 'dates.c', 'pickers.c'))
    # Compile separately so editing a probe does not rebuild the entire CUI engine.
    # Preprocess on every lookup, including the generated inventory and new headers.
    compiler = ['ccache', 'cc'] if shutil.which('ccache') else ['cc']
    env = dict(os.environ, CCACHE_NODIRECT='1', CCACHE_COMPILERCHECK='content')
    objects = []
    for i, unit in enumerate(units):
        obj = directory / f'{i}.o'
        subprocess.run([*compiler, '-std=gnu99', '-O2', '-pthread', '-I', module,
                        '-I', directory, '-c', unit, '-o', obj], env=env, check=True)
        objects.append(obj)
    exe = directory / 'behavior'
    subprocess.run(['cc', '-pthread', *objects, '-lm', '-o', exe], check=True)
    subprocess.run([exe], cwd=directory, check=True)

    # Compile the pinned desktop renderers outside the portable provider.
    render = module / 'upstream/src/render'
    private = dict(env, HARMONY_DESKTOP_RECOVERY='0', XDG_RUNTIME_DIR=scratch,
                   LIBGL_ALWAYS_SOFTWARE='1', GALLIUM_DRIVER='llvmpipe', LP_NUM_THREADS='2',
                   VK_DRIVER_FILES='/usr/share/vulkan/icd.d/lvp_icd.json')
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
        private.pop(key, None)
    for platform in ('x11', 'wayland'):
        exe = directory / platform
        flags = (['-DCUI_WAYLAND', '-lwayland-client'] if platform == 'wayland' else
                 [render / 'cui_render_gl.c', '-lGL', '-lX11'])
        subprocess.run(['cc', '-std=gnu99', '-pthread', '-DCUI_VULKAN', '-I', module,
                        here / 'gpu.c', render / 'cui_render_vulkan.c', *objects[probe_count:],
                        *flags, '-lvulkan', '-lm', '-o', exe], check=True)
        if platform == 'x11':
            subprocess.run(['xvfb-run', '-a', exe], env=private, check=True, timeout=20)
        else:
            fd = os.open(directory, os.O_DIRECTORY)
            private['XDG_RUNTIME_DIR'] = f'/proc/{os.getpid()}/fd/{fd}'
            private['WAYLAND_DISPLAY'] = 'cui-test'
            with subprocess.Popen(['weston', '--backend=headless', '--socket=cui-test',
                                   '--shell=kiosk-shell.so', '--no-config', '--log=' + str(directory / 'weston.log')],
                                  env=private) as server:
                try:
                    for _ in range(200):
                        if (directory / 'cui-test').exists() or server.poll() is not None:
                            break
                        time.sleep(.01)
                    subprocess.run([exe], env=private, check=True, timeout=20)
                finally:
                    server.terminate()
            os.close(fd)
