# Portable ZX desktop applications

## Terminal package delivery — lock update pending

The registry publish landed: generation 22 serves `ziran/terminal@e9214d7a`
(manifest `8e4a98e3…`, vendored libvterm `ec29467`). The app lock still pins
the older staged package `471d8d1e`. `zxpm update --latest` aborts because the
uncommitted compiler refactor does not link (`frontend_pack_website` is
undefined) and the update path validates package APIs through the launcher.
Master moved to `6ea9fbf` (vendored libvterm `679530d`); the terminal owner is
finishing the compiler refactor, an IBus keyboard fix and the default
startup-folder app fix, then republishes and handles build/install.

1. After the compiler links again: `zxpm update --latest` in
   `apps/kryon/terminal`; verify the lock moves to the published commit and
   every hash validates; repeat the install into an empty cache.
2. `make -C apps/kryon/terminal check zx`, rebuild the native app and pass
   the same ZX image to Linux and Chromium. Verify the unavailable-PTY
   reason, paste, Find after exit, tab lifetime, session restore and opening
   a folder from Explorer on a private display.
3. Commit the public manifest and lock together, push the app revision and
   update its Ziran gitlink. Delete this plan when resolved.
