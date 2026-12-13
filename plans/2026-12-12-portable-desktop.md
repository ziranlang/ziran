# Portable ZX desktop applications

## Terminal package delivery — lock update pending

The public index still serves `ziran/terminal@e9214d7a` and the app lock
pins an unpublished `471d8d1e`. The current build uses the explicit local
link to `modules/terminal` at `6ea9fbf` (libvterm `679530d`). The compiler
links again. The registry has no manifest yet for that revision.

1. Publish the pinned Terminal module through the root `terminal` package
   group. Confirm the public manifest matches the gitlink before removing
   the local link. Update `apps/kryon/terminal` to the published revision,
   verify all lock hashes and repeat the install into an empty cache.
2. `make -C apps/kryon/terminal check zx`, rebuild the native app and pass
   the same ZX image to Linux and Chromium. Verify the unavailable-PTY
   reason, paste, Find after exit, tab lifetime, session restore and opening
   a folder from Explorer on a private display.
3. Commit the public manifest and lock together, push the app revision and
   update its Ziran gitlink. Delete this plan when resolved.
