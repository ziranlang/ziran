# Portable ZX desktop applications

Finish Kryon Explorer and Terminal by building the reusable parts in Ziran first.
Developers and AI assistants should be able to describe a screen in ordinary TypeScript,
TSX and CSS, compile it once, and give the **same `.zx` image** to different
runners. A Linux build may also compile that image to native code. The runner
supplies access to the machine. The image owns the behavior of the application
and its modules.

**First deliverable** — Open a directory in Explorer, rename a large binary file,
see the change in a second view and move it to Trash and back. In parallel with
that work, prove that the terminal parser and screen can run from ZX without a
shell or a display. These two exercises cover the largest uncertainties before
we commit to a larger set of widgets.

## What an app author writes

Use the [existing TSX and CSS conventions](../docs/ui-components.md). The
primary authoring style is React-style function components with typed props,
hooks, semantic elements, named event handlers and CSS classes. Keep the
existing Ziran compiler, [React module](https://git.waozi.xyz/kryon/react/src/branch/master/README.md) and
[Material components](https://git.waozi.xyz/ziran/mui/src/branch/master/README.md). There is no second app
language, JavaScript runtime requirement or toolkit markup to learn.

To try this example in the Ziran tree, put the two blocks in `main.tsx` and
`screen.css` under `examples/desktop/`. Run `./ziran check examples/desktop/main.tsx`
from the root. The button reads the host's configured namespace root on demand.
Use a small directory because this call is synchronous and bounded. The
production list will consume pages asynchronously.

```tsx
import { createRoot, useState } from "../../modules/react";
import { Button } from "../../modules/mui/material";
import { namespaceRequest } from "../../modules/namespace/namespace";
import "./screen.css";

function App() {
  const [status, setStatus] = useState("Choose Refresh to read this folder.");

  function refresh() {
    const result = namespaceRequest({ op: "list", path: "/" });
    if (!result.ok) {
      setStatus(result.message);
      return;
    }
    const entries = result.entries;
    setStatus(
      entries === undefined ? "Missing listing" : `Items in folder: ${entries.length}`
    );
  }

  return (
    <main className="mui folder">
      <h1>Folder</h1>
      <Button variant="outlined" onClick={refresh}>
        Refresh
      </Button>
      <p role="status">{status}</p>
    </main>
  );
}

const render = createRoot(App);
export default (
  <window title="Folder" w={480} h={320}>
    {render()}
  </window>
);
```

```css
.folder {
  display: flex;
  flex-direction: column;
  align-items: flex-start;
  gap: 12px;
  padding: 16px;
  color: var(--mui-text);
  background: var(--mui-surface);
}
```

For a native run, set `ZX_NAMESPACE_ROOT` to the intended directory. Build the
portable image from the repository root.

```sh
./ziran build examples/desktop/main.tsx --target zx -o examples/desktop/build/desktop.zx
```

For installed packages, use public imports such as `ziran/react`,
`ziran/mui/material` and `ziran/namespace/namespace`. The compiler resolves
these through the app's [manifest and lock](../docs/packaging.md). Keep source
paths and package imports out of the same published example.

### The target API

The following is a **proposed** view contract. Each fragment belongs in its
own app. The parent passes values and handlers. The controls handle input,
focus and rendering. The underlying models also work without a window.

```tsx
<FileList
  entries={folder.entries}
  selectedIds={selection}
  onSelectionChange={setSelection}
  onOpen={openEntry}
  onRename={renameEntry}
/>

<TerminalView
  session={activeSession}
  onTitleChange={setTitle}
  onOpenLink={openLink}
/>
```

- Keep the app entry for window composition, `src/` for screens and app
  decisions, CSS for presentation and the manifest for dependencies. Use
  `value`/`onChange`, `open`/`onClose`, `disabled`, `children` and stable keys
  consistently. Extend an existing control before adding a desktop variant.
- Use a small typed adapter such as `useDirectory(location)` for a mounted
  view. It should expose entries, loading state, an error and a refresh action.
  Mounting subscribes to the shared ZX model and unmounting releases the
  subscription. Keep listing, sorting and mutation rules in the model so CLI,
  Lua and TSX consumers observe the same results.
- Each app defines one action per command. Menu items, shortcuts and toolbar
  buttons invoke the same handler and share its enabled state. Editors own
  their editing keys. A dialog restores focus to the invoking control.
- State belongs to one owner. Wrap stateful children with `component`, key tabs
  by stable ID and clean up subscriptions when the owner unmounts. Existing
  signal-driven screens can adopt the controls incrementally. Keep OS calls,
  job polling, terminal escape parsing and byte conversion out of render.
- Ship typed exports, generated declarations, one minimal working example and
  a list of supported props, events, errors and hosts with each public entry.
  Point the module catalog and authoring guide at the same checked examples.
  Explain the few differences from React, including `createRoot`, `<window>`,
  hook lifetime and the [supported TypeScript subset](../docs/typescript.md).
- Verify the authoring experience by implementing two small changes using only
  those docs and declarations. Add a Show Hidden control and a Find action to
  the respective examples. Neither change should require reading provider code,
  inventing an import, adding a compiler intrinsic or editing a second frontend.

## What goes into the image

```text
Explorer.tsx + CSS                     Terminal.tsx + CSS
        |                                      |
        +-------- typed public entries --------+
                           |
       ZX components, models, algorithms and app state
                           |
             explicit, versioned host operations
                           |
    Linux services   browser services   other runner services
```

1. **App** — TSX describes screens and application-specific choices. Keep
   app names, profile formats, translations, shortcuts, bookmarks and window
   policy in their owning apps. C and Lua callers can use the same module
   exports. Keep the generic apps independent of Harmony.
2. **Portable module** — Write reusable logic and components in the
   [portable C99 subset](../docs/c99.md). Compile them into ZX. A TS entry
   imports the C units and provides types. Build components with the shared
   [UI builders](https://git.waozi.xyz/ziran/ui/src/branch/master/components.h) and keep CSS as resources. Share
   dependencies through public entries and headers. A parser or a copy state
   machine implemented solely in a native library or browser Wasm still needs
   to move into ZX.
3. **Host** — Bind only the operations that need the OS through the existing
   [host registry](https://git.waozi.xyz/ziran/host/src/branch/master/README.md). Declare services in `service.json`
   and keep existing native bindings in their module's `native.json` while
   migrating. Providers own OS handles, system calls and toolkit interaction.
   Keep them in C with minimal platform glue. Use typed control
   messages and bounded binary transfers through the existing service ABIs.
   Define an operation version, ownership, size limits, cancellation and error
   results alongside each public signature. Preserve existing wire identities.
   Keep raw pointers, platform object types and toolkit names out of app APIs.
4. **Runner** — Load only requested providers. A headless directory tool or
   terminal parser must run without linking a window system. A native binary,
   Android package or browser host may contain different platform code. Verify
   the portable image separately before verifying each packaged application.

Use the [ZIP module](https://git.waozi.xyz/ziran/zip/src/branch/master/README.md) as a boundary example. Archive
processing runs in ZX, and the host handles actual files. Keep the existing
[GTK 3 appearance provider](https://git.waozi.xyz/ziran/theme/src/branch/master/README.md), system picker and
Pango text rendering on Linux. Use [GIO file operations](https://docs.gtk.org/gio/iface.File.html)
and [application handlers](https://docs.gtk.org/gio/iface.AppInfo.html) behind
explicit Linux services.
A toolkit change should affect the provider and its integration tests only.

## Module boundaries

Names in backticks below refer to existing packages unless marked proposed.
Start with entries in the owning module. Create a separate package when a
consumer needs a distinct dependency or lifecycle. Keep dependency direction
from views to models to host contracts. The headless layers never import views.

| Owner | Work compiled into ZX | Operations supplied by the host |
| --- | --- | --- |
| `namespace` and `files` | Keep rooted paths, picker and private workspace contracts. Add a filesystem entry for typed references, paged listings, metadata and binary streams. | Enumerate, stat, open, read, write, commit, rename, watch and close within the supplied root. |
| `file-operations` (proposed) | Batch planning, conflict decisions, traversal, cancellation, progress, operation history and restore rules. | Use filesystem primitives and explicit Trash, restore and enumeration operations. |
| `desktop` (proposed) | Typed locations, handler choices, MIME results, application launch requests and device change events. | Resolve associations, list volumes, open a file or URI with the chosen handler, query the system icon theme. |
| `clipboard` and UI input | Encode and decode file lists, copy or cut intent, transfer state and drop actions. Preserve the text API. | Own selections, negotiate native formats and deliver drag events and bytes. |
| `icons`, `raster`, `theme`, `ui`, `mui` | Icon selection, thumbnail sizing and cache policy, list virtualization, accessible menus, tabs, splitters and focus behavior. | Supply theme metrics, system artwork, font shaping, surface drawing and OS window events. |
| `terminal` | VT decoding, screen cells, cursor modes, key encoding, scrollback, selection, search, links, dirty ranges and the terminal view. | Supply a PTY byte stream, resize and exit notifications, font metrics and drawing primitives. |

Put the higher-level filesystem API in a separate `namespace` entry. Keep
`files` focused on the picker and private workspace. Extract shared stream
contracts into a headless entry that both can import without linking GTK.
Expose watches and file jobs independently of the React adapter. Keep PTY
access out of the terminal engine's import graph so the same engine can be
loaded by a console tool or a browser without a PTY provider.

Keep each new generic nonvisual package under Ziran and reusable visual packages
and standalone apps under Kryon. Preserve existing package IDs and repositories.
Use the [current module map](../modules/repositories.md) for ownership. Keep
system pickers and UI-dependent launchers out of headless filesystem imports.

## Contracts to settle before porting the screens

### Files and desktop integration

The current [namespace](https://git.waozi.xyz/ziran/namespace/src/branch/master/README.md) lists up to 4,096
entries and reads or writes up to 1 MiB of UTF-8 text. Explorer currently
implements rename through recursive copy and removal in `src/store.ts`.
The [files module](https://git.waozi.xyz/ziran/files/src/branch/master/README.md) already has binary readers,
writers and picker jobs for private workspaces. Reuse those patterns while
keeping user directories and temporary workspaces distinct.

- **References.** Give the app an opaque file reference, a stable entry ID,
  display name, kind, size, modification time and supported operations. Keep
  original name bytes and provider identity separate from labels. Preserve
  distinct names that look alike. Define rename identity, symlink behavior,
  root boundaries and URI semantics. Keep rooted callers' existing guarantees.
- **Lists.** Open a directory cursor, read bounded pages, then close it.
  Subscribe to changes with a view generation ID. Discard stale results after
  navigation. Coalesce changes and rescan after overflow. A failed refresh
  keeps the last successful view and reports the error. Preserve selection by
  identity and virtualize rows using `ui`'s existing range calculations.
- **Writes.** Rename within a filesystem with a real rename operation. For
  an explicit cross-volume move, preflight the destination, stream bytes to a
  staged file, verify completion, commit and only then remove the source.
  Preserve existing destinations on conflicts and handle partial results per
  item. For a directory, account for every child before removing its parent.
  Never pass file payloads through the text request or load a whole tree into
  the UI. Keep picker cancellation separate from write completion.
- **Jobs.** Return a job ID for long operations. Make progress, conflicts,
  cancellation and completion observable from ZX. Give every job one terminal
  outcome with per-item results. Close watchers, cursors, writers and jobs on
  disposal. A cancelled job reports work already committed. Undo uses the
  recorded destination identity and refuses to overwrite later user edits.
- **Desktop.** Separate Trash, restore and confirmed permanent deletion.
  Include emptying Trash as a separate confirmed operation. A failed Trash
  request leaves the original in place. Map Delete to Trash
  and Shift+Delete to confirmed permanent removal. Reuse one handler lookup
  for Explorer's Open With and Terminal's links. Exchange real file lists with
  other desktop apps. Treat filenames as data throughout, including when
  opening Terminal in a folder.

### Terminal

The current [terminal client](https://git.waozi.xyz/ziran/terminal/src/branch/master/client.c) calls a service
whose [Linux implementation](https://git.waozi.xyz/ziran/terminal/src/branch/master/service.json) includes the
parser, `screen.c`, `draw.c` and `pty.c`. The portable client alone cannot
emulate a terminal. Separate these responsibilities before measuring parity.

- **Engine.** Define a display-free ZX entry that consumes bytes and resize
  events, exposes changed cell ranges and emits reply bytes. Start with the
  pinned libvterm fork. Compile a representative parser and screen path using
  the C99 frontend, including callbacks, allocation and Unicode tables. Fix
  portability gaps in the owning upstream or compiler, preserve attribution
  and update pins. Leave vendored sources untouched. Measure this early.
- **Session.** Implement a narrow PTY service for spawn, bounded reads and
  writes, backpressure, resize, current directory, exit and close. Keep child
  ownership and reaping in the OS provider. The ZX controller owns input
  modes, history, selection, search, links and the session lifecycle. Close
  only the session owned by the closing tab. Handle exit during pending I/O.
- **View.** Draw changed rows using the shared surface and text primitives.
  Keep the cursor, selection, cell widths, scroll offset and damage calculation
  in ZX. Batch glyph runs and input bytes across the host boundary. Compare
  throughput, resize latency, idle CPU and memory against the current Linux
  build with the same font, history and workload before switching over.
- **Product.** Preserve Terminal's CLI options, profile and session file
  formats, tab operations, dropdown behavior and user colors. Apply system
  styling to the window controls independently of the terminal palette.
  Test keyboard focus, paste and link actions with a real child process.

### Capability behavior

Use the existing service registry to report supported operations per host and
per location. Distinguish an unsupported feature from a temporarily unavailable
service, a denied operation, cancellation and a conflict. Translate errors at the
app boundary. Disable an unavailable action with a reason and return a typed
error to callers. If a required service is absent, explain why the app cannot
start that operation. Never silently switch roots, launch substitutes or
simulate a shell.

| Capability | Linux desktop target | Browser verification with the same image | Other hosts |
| --- | --- | --- | --- |
| View state, selection, sorting, VT engine | Run ZX and compare with the native build | Run the same ZX logic and compare outputs | Run on every supported ZX runner |
| Directory access | Explicit root and supported desktop locations | Real browser namespace and only the operations it supplies | Use actual host files or document handles when available |
| Trash, watches, icons, Open With, clipboard | Exercise actual desktop providers | Check each declared operation and explicit unavailable results | Add adapters per capability and verify on that platform |
| Interactive local shell | Linux PTY and a real child | No local PTY assumption. Exercise the engine with captured byte sequences separately. | Require a working process and PTY provider before claiming live support |
| Multiple windows | Independent windows, focus and close lifetime | Verify only when the runner supplies the window capability | Verify each window host independently |

Linux is the first complete desktop target. Browser execution is a portability
requirement from the first module. Native Windows and Android desktop parity
are separate provider work. Keep a per-entry support table in the public docs
so an app author can see which operations require a particular host.

## Delivery order and exit criteria

The ranges below are planning estimates in engineering days for one developer.
They include integration and local verification. Re-estimate after the first
parser build and the first binary move. Compiler work uncovered there and new
OS backends can change the schedule substantially.

| Stage | Work and dependency | Exit criterion | Days |
| --- | --- | --- | --- |
| 0. Establish the baseline | Inspect both lockfiles, installed declarations, local package links and reference behavior. Check a small authoring example and the VT parser path. | Both apps build from their declared packages without local overrides. Record the first unsupported parser construct or demonstrate a headless round trip. | 2–4 |
| 1. Filesystem | After 0, add references, paged enumeration, streams, native rename and change events. | A headless client and Explorer share one API. A large binary rename keeps its identity and bytes. Two views converge after changes. | 4–7 |
| 2. Safe operations | After 1, add jobs, conflict handling, cross-volume moves, Trash, restore and history. | Complete the first Explorer deliverable. Exercise cancellation, collisions and partial failure with disposable directories. | 4–7 |
| 3. Shared desktop UI | After 0, extend system theme, menu actions, file clipboard, drag-and-drop, handlers, icons and window ownership. Integrate with 1. | Copy files between Explorer and a desktop file manager, open a file with the selected app, and open Terminal in that directory. | 4–8 |
| 4. Explorer parity | After 2 and 3, add thumbnails, previews, tree, split views, tabs across panes, places, devices, bookmarks and multiple windows. | Compare each workflow with legacy Explorer. Review disabled actions, localized labels, keyboard navigation, undo and window independence. | 5–9 |
| 5. Portable Terminal | Start after 0. Move the engine and session policy into ZX, add the view and connect the real PTY. Use 3 for desktop integration. | Identical replay results on native and browser runners. Validate a live shell, tabs, session restore and rendering performance on Linux. | 8–16 |
| 6. Integration | After 4 and 5, check published interfaces, supported hosts, packaging and authoring examples. | Run the acceptance matrix below with locked packages. Resolve regressions and document remaining host limitations individually. | 3–5 |

The filesystem and Terminal engine work can proceed independently after stage 0. Share file
references and action signatures before building their visual controls. Budget
**30–56 engineering days** for the full scope under these assumptions. The
Linux polish estimate for Terminal alone excludes moving emulation into ZX.

### Risk decisions

- If a required binding prevents an image from loading on a host, split the
  optional entry or fix service resolution before integration. A runtime
  availability check cannot help when the linker has already failed.
- If parser throughput is too low, profile the portable engine, allocations
  and boundary crossings independently. Optimize the measured cost, including
  the C99 compiler where necessary. Keep a single implementation of VT rules.
- If the file operation model cannot represent an original name or reliable
  destination identity, resolve that contract before enabling destructive
  actions. Keep history and recovery data compatible across upgrades.

## Acceptance and handoff

- **Package reproducibility.** From each app, restore with `../../../ziran install`.
  Check against the locked declarations with `tools/check-installed-types.py`
  where applicable. Verify that the app config resolves those declarations.
  Use `./ziran check` on `apps/kryon/explorer/explorer.tsx` and
  `apps/kryon/terminal/terminal.tsx` from the root. Fix dependencies upstream,
  update manifests and locks together, and repeat with no local links. Confirm
  that `make -C apps/kryon/terminal check` uses the installed layout.
- **Portable execution.** Build each public entry and both apps to `.zx`.
  Inspect exports, dependencies and host bindings with `./ziran inspect`.
  Record the digest of each image once and feed those exact bytes to the
  native and browser runners. Compare model state, errors, byte output and
  selection after the same inputs. Check a pure consumer without a display.
  Verify that a type-only import does not initialize a provider. Exercise one
  non-TS caller against the same public entry.
- **File correctness.** Use disposable roots with more than 4,096 entries,
  empty files, embedded zeroes, files larger than 1 MiB, non-UTF-8 names,
  symlinks and a destination conflict. Compare file bytes and metadata after
  rename, copy, cancellation, restore and undo. Test an actual second volume
  before claiming cross-volume support. Confirm watch cleanup after tab close.
- **Terminal correctness.** Replay split UTF-8, combining and wide characters,
  alternate screen transitions, resize, colors, cursor modes, bracketed paste,
  OSC 8 links and long scrollback. Compare cells, attributes, cursor and reply
  bytes after each step. Exercise real interactive input, child exit, repeated
  tab open/close and session restoration separately.
- **UI and performance.** Use a private display and isolated configuration.
  Check narrow, phone and wide layouts, high DPI, light and dark themes,
  keyboard-only navigation, accessible names, focus restoration and long
  translations. Use existing UI coverage for shared component changes.
  Measure time to first directory page, peak memory, scroll and input latency,
  idle work and terminal throughput on matched workloads. Investigate regressions
  before removing an existing implementation.
- **Delivery.** Verify each module in its own repository first. Update consumer
  locks and Ziran submodule pins only for verified changes. Keep the examples,
  capability table and package declarations in sync. Track source verification,
  distribution and installation separately. Remove completed work from this
  plan as it lands.
