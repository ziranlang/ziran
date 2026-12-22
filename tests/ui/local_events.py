#!/usr/bin/env python3
"""Local signals through a native-built tree; reuse built providers, no display.

The expression-root case diagnoses the Entity profile lifetime failure: its
handler runs, then evaluating App() constructs fresh local signals. The mounted
component case must preserve the signal through pointer and keyboard dispatch.
"""
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]

HOST = r'''

#include "zx/ui/internal.h"
#include "zx/ui/builder.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void zx_view_prepare(ZxRuntime *);

int platform_apply(const App *app) {
  (void)app;
  return 0;
}

void platform_redraw(const App *app) {
  (void)app;
}

static ZxValue profile(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)self;
  assert(count == 1);
  ZxValue children[] = {zx_get(r, args[0], zx_utf8(r, "display"))};
  return zx_ui_element(r, "section", NULL, 0, children, 1);
}

static Node *node(const char *id) {
  int index = ui_node_find(zx_ui.bundle, id);
  assert(index >= 0);
  return &zx_ui.bundle->node[index];
}

static void report(const char *phase) {
  printf("%s instance=%s state=%s clicked=%s modal=%d\n", phase, node("instance")->text,
         node("state")->text, node("clicked")->text,
         ui_node_find(zx_ui.bundle, "modal") >= 0);
}

static void check(int opened, const char *clicked) {
  assert(!strcmp(node("state")->text, opened ? "open" : "closed"));
  assert(!strcmp(node("clicked")->text, clicked));
  assert((ui_node_find(zx_ui.bundle, "modal") >= 0) == opened);
}

int main(int argc, char **argv) {
  assert(argc == 3);
  int stable = !strcmp(argv[2], "component");
  FILE *file = fopen(argv[1], "rb");
  assert(file);
  fseek(file, 0, SEEK_END);
  long size = ftell(file);
  rewind(file);
  unsigned char *bytes = malloc((size_t)size);
  assert(bytes && fread(bytes, 1, (size_t)size, file) == (size_t)size);
  fclose(file);
  ZxRuntime runtime = {0};
  zx_load(&runtime, bytes, (size_t)size);
  zx_view_prepare(&runtime);
  zx_register_native(&runtime, "test.profile", profile);
  zx_start(&runtime);
  css_reset();
  zx_ui.runtime = &runtime;
  zx_ui.bundle = calloc(1, sizeof *zx_ui.bundle);
  assert(zx_ui.bundle);
  zx_ui_update();
  report("initial");
  check(0, "0");
  assert(!strcmp(node("instance")->text, "1"));
  Node *button = node("open");
  zx_ui_click(button->x + button->w / 2, button->y + button->h / 2);
  report("activated");
  check(stable, "1");
  for (int i = 0; i < 5; i++) {
    zx_ui_update();
  }
  report("refreshed");
  check(stable, "1");
  if (stable) {
    assert(!strcmp(node("instance")->text, "1"));
    assert(zx_ui_activate((int)(node("close") - zx_ui.bundle->node)));
    check(0, "1");
    assert(zx_ui_activate((int)(node("open") - zx_ui.bundle->node)));
    check(1, "1");
    assert(zx_ui_dismiss());
    zx_ui_update();
    check(0, "1");
    puts("pointer open, keyboard close/reopen and dismiss preserve local state");
  } else {
    assert(strcmp(node("instance")->text, "1"));
  }
  return 0;
}
'''

SOURCE = '''import { signal, native } from "ziran";
let made = 0;
let clicked = 0;
const buildProfile = native("test.profile");
function Settings() {
  const opened = signal(false);
  const id = ++made;
  return (
    <div>
      <button
        id="open"
        onClick={() => {
          clicked = id;
          opened.value = true;
          return true;
        }}
      >
        Open
      </button>
      <p id="state">{opened.value ? "open" : "closed"}</p>
      <p id="instance">{id}</p>
      <p id="clicked">{clicked}</p>
      <dialog
        id="modal"
        open={opened.value}
        onCancel={() => {
          opened.value = false;
        }}
      >
        <button
          id="close"
          onClick={() => {
            opened.value = false;
          }}
        >
          Close
        </button>
      </dialog>
    </div>
  );
}
function Profile() {
  return buildProfile({ display: <Settings /> });
}
export function App() {
  return (
    <main>
      <Profile />
    </main>
  );
}
export default (
  <window width={500} height={400}>
    ROOT
  </window>
);
'''


def main():
    env = dict(os.environ)
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY',
                'DBUS_SESSION_BUS_ADDRESS'):
        env.pop(key, None)
    env['HARMONY_DESKTOP_RECOVERY'] = '0'
    # Reuse actual built runtime/UI providers. Never rebuild shared tools here.
    for name in ('ziran-compile', 'libzx.a', 'zx-view.so'):
        assert (ROOT / 'build' / name).is_file(), name
        with (ROOT / 'build' / name).open('rb') as file:
            print(name, hashlib.file_digest(file, 'sha256').hexdigest())
    with tempfile.TemporaryDirectory(dir=env.get('TMPDIR')) as temporary:
        work = Path(temporary)
        host = work / 'host.c'
        host.write_text(HOST)
        executable = work / 'host'
        subprocess.run([
            'cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-Isrc', str(host),
            'src/zx/context.c', 'src/zx/apps.c', 'modules/json/host.c',
            '-Wl,--export-dynamic',
            '-Wl,--whole-archive', 'build/libzx.a', '-Wl,--no-whole-archive',
            str(ROOT / 'build/zx-view.so'),
            '-Wl,-rpath,' + str(ROOT / 'build'), '-lm', '-ldl', '-pthread',
            '-o', str(executable),
        ], cwd=ROOT, env=env, check=True, timeout=60)
        for label, entry in (('expression', '{App()}'),
                             ('component', '<App/>')):
            source = work / 'main.tsx'
            source.write_text(SOURCE.replace('ROOT', entry))
            image = work / 'main.zx'
            subprocess.run([ROOT / 'build/ziran-compile', 'encode', source,
                            '-o', image], cwd=ROOT, env=env,
                           check=True, timeout=60)
            result = subprocess.run([executable, image, label], cwd=ROOT, env=env,
                                    check=True, capture_output=True, text=True,
                                    timeout=15)
            print(label + ':\n' + result.stdout, end='')
    print('PASS native local events: dispatch, native slot, modal state and root lifetime')


if __name__ == '__main__':
    main()
