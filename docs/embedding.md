# Embedding ZX UIs in native applications

A compiled ZX UI runs as its own process and can live inside an existing
native X11 window. The host keeps its own event loop and toolkit; the ZX
runner reparents into a window the host provides and fills it. The host
controls geometry, visibility, focus and lifetime through a small C API.

The same runner serves console programs, services and UIs, so an embedded
ZX application executes for real: its declared native providers load
through the normal launch configuration, its arguments arrive on the
command line and its durable data stays in its own store.

## The C host API

The library lives in `src/zx_embed.h` and `src/zx_embed.c` and builds as
`build/zx_embed.a` (static) and `build/zx_embed.so` (shared). It needs
Xlib and POSIX only; the host passes its own `Display *` and never gives
up its event loop.

```c
#include "zx_embed.h"

Display *display = /* the host's existing connection */;
Window container = /* the window the UI must occupy */;

const char *argv[] = {"/opt/app/ziran-ui", "/opt/app/kanban.zx",
                      "/home/wao/notes/.kanban", NULL};
ZxEmbedConfig config = {.argv = argv, .display = display, .parent = container};
char error[256];
ZxEmbed *embed = zx_embed_start(&config, error, sizeof error);

/* Once per host event loop pass: reap the child, drain its error tail and
 * read the handshake. */
zx_embed_tick(embed);
if (zx_embed_state(embed) == ZX_EMBED_READY) {
  zx_embed_rect(embed, 0, 0, width, height);
  zx_embed_focus(embed);
}

/* Before the host quits. */
zx_embed_stop(embed);
zx_embed_free(embed);
```

States: `ZX_EMBED_PENDING` (starting), `ZX_EMBED_READY` (the runner
window lives inside the parent), `ZX_EMBED_EXITED` (clean end, including
a stop the host requested or the parent window dying) and
`ZX_EMBED_FAILED` (the child died another way; `zx_embed_error` holds the
tail of its standard error). `zx_embed_window` returns the runner's X11
window once ready; `zx_embed_show`, `zx_embed_hide`, `zx_embed_rect` and
`zx_embed_focus` act on it. Commands queued before the handshake apply
when the runner reports readiness.

## Runner embed mode

`zx_embed_start` launches the child with `ZIRAN_EMBED_PARENT` set to the
parent window id. A host that execs the runner itself can pass the same
information as an option instead:

```sh
ziran-ui --embed-parent WINDOWID app.zx ARGUMENT...
```

In embed mode the runner opens undecorated, reparents itself into the
parent, fills it and publishes its window as the `_ZIRAN_EMBED_WINDOW`
property (type `XA_WINDOW`) on the parent, with `_NET_WM_PID` on its own
window. It keeps filling the parent while the parent resizes; a host
that positions the runner manually uses `zx_embed_rect` afterwards. When
the parent window is destroyed the runner exits cleanly on its own, so
the host never manages orphans. Keyboard focus follows the host: call
`zx_embed_focus` when the host panel gains focus.

## Launching packaged applications

Hosts that embed provider-backed applications must not run a compiler at
application start. Build once with the package export:

```sh
./ziran package SOURCE|IMAGE.zx -o DIRECTORY
```

The folder contains the runner (`ziran-ui`, or `ziran-run` for entries
without a UI), the image (`NAME.zx`), prebuilt provider libraries under
`providers/` and the launch configuration `launch.json`:

```json
{
  "root": ".",
  "image": "kanban.zx",
  "libraries": [
    {
      "path": "providers/0e2b...so",
      "name": "harmony",
      "entry": "zx_harmony_prepare",
      "stringService": false,
      "ui": true
    }
  ]
}
```

Paths resolve relative to the configuration file, so the folder is
relocatable as a unit. The runner consumes it through the environment or
an option:

```sh
ZIRAN_RUN_CONFIG=/opt/app/launch.json /opt/app/ziran-ui /opt/app/kanban.zx /data/board
/opt/app/ziran-ui --config /opt/app/launch.json /opt/app/kanban.zx /data/board
```

The image stays on the command line so the application's `process.argv`
keeps the shape `<runner> <image.zx> <arguments...>`; the optional
`image` field only covers launches without a command-line image.
`root` is the application root exposed to filesystem and asset providers
(default: the package folder).

## Linux buffer services

A synchronous service that only exchanges UTF-8 can export `zx_c_service_v1`
with the `ZxCService` signature from `modules/host/c_service.h`. Set the
library's `entry` to `zx_c_service_v1` and `stringService` to `true`. The
application calls `service(name)(request)` as usual. The shared object must
itself define the entry. It needs no runtime headers or heap layout table.

The host owns both buffers for the duration of the call. Read exactly the
request byte count, write at most the supplied reply capacity and return the
number of bytes written, or -1 for no reply. Neither buffer requires a trailing
NUL. The host limits each to 1 MiB. Keep no pointers after return. Use a
runtime provider for asynchronous work or direct access to ZX values. Those
providers and existing custom entry names still require `zx_provider_abi_v1`.
See `tests/runtime/buffer-service.c` and `tests/runtime/provider_abi.py`.

## Embedding the Harmony Kanban

Harmony's project host creates a container window at the board content
rectangle and runs the packaged Kanban inside it:

```c
const char *argv[] = {"/opt/harmony/kanban/ziran-ui",
                      "/opt/harmony/kanban/kanban.zx", board_path, NULL};
ZxEmbedConfig config = {.argv = argv, .display = display, .parent = container};
```

with `ZIRAN_RUN_CONFIG=/opt/harmony/kanban/launch.json` in the child
environment. The host maps and unmaps the container as boards open and
close, resizes the container with the panel and stops the embed handle
when the panel is destroyed.

## Verifying on a private display

GUI checks run on a private Xvfb with the desktop environment cleared
(`DISPLAY`, `WAYLAND_DISPLAY`, `XAUTHORITY`,
`DBUS_SESSION_BUS_ADDRESS` unset, `HARMONY_DESKTOP_RECOVERY=0`). A bare
Xvfb has no input method, so also set `XMODIFIERS=@im=none` for the
runner; a real desktop session needs no such setting.
