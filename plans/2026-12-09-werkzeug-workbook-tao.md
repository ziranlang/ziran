# Werkzeug and Workbook on Ziran: open work

Owner, 2026-12-09: "since workbook and werkzeug are all crucial apps that we
must acutaly fulyl migaret to tao our new ziran verison so we cannot jsut
erplace it wtih c acutalyl need to implment fulyl in our new tao ziran and
imlpmnet any moudles we are mising fulyl in our new system", "thta includes
all our werkzeug apsp taht we have".

## Already done

These are recorded in git history, not here:

- The Workbook app: the Gnumeric module, editor, formula bar fix, `cell` and
  `geld`. It's installed from `apps/kryon/workbook`.
- The Werkzeug v1 dashboard and Pass migration.
- The Pass, Calculator, Clock and Calendar models.
- The Auth model.

Building the Gnumeric module on Omega needs
`PKG_CONFIG_PATH=$HOME/Tools/libgnumeric-dev/usr/lib/x86_64-linux-gnu/pkgconfig:$HOME/Tools/libgnumeric-dev/usr/lib/pkgconfig`.

## Open

- [ ] **Workbook engine.** A portable engine for new workbooks, CSV, and hosts
  without Gnumeric (Android, web), behind the same `workbook.ts` surface.
  - XML and gzip become C modules.
  - It must match the original `cell` on its test files.
- [ ] **Werkzeug host** (`apps/waozi/werkzeug`):
  - device-credential save and unlock;
  - account sync and device linking;
  - each tool hosted as its own ZX image, through a generic runtime bridge: a
    binary image resource plus a host binding for mounted child views;
  - testing with the original Android release keystore.
- [ ] **Werkzeug tools:**
  - the hosted UI for Calculator, Clock and Calendar;
  - Gallery, built on `modules/image-folders`, which is still uncommitted;
  - the rest of Pass beyond create-only.
- [ ] **Auth** (`apps/waozi/auth`): the Gitea repository, and the UI.
- [ ] **Task Manager** (`apps/waozi/taskmgr`): not started.

No lane is working on Werkzeug, Auth or Task Manager now. The earlier
`codex-tao-werkzeug-tao` task is in Waiting. The coordinator assigns a lane.
