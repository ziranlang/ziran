# Portable ZX desktop applications

## Terminal package delivery — blocked on registry publish

The portable engine, controller, view and app are verified locally. The root
checkout pins `modules/terminal` at `7c7a207`, which vendors libvterm
`f867c7c`; all 324 replay snapshots match native and Chromium and the 10k-row
desktop burst improved 8.77 → 4.09 s. The app's committed lock still pins the
staged package `ziran/terminal@471d8d1e` (manifest `215fbdd2…`, engine
`df26266c…`, terminal `baf47cc5…`, view `8a9edd3d…`); installed desktop and
Harmony copies run `7c7a207` through the explicit source link.

Everything below waits on the terminal publisher. `ziran install` of the
`471d8d1e` pin currently returns HTTP 404; the publisher request targets
`7c7a207` and is blocked locally by uncommitted compiler work (coordinator
scope — [SDK publisher](../tools/packages/README.md#publishing), `terminal`
group, clean toolchain).

1. Publish and verify the commit and immutable manifest SHA-256 in the public
   index.
2. `ziran update` + `ziran install` in `apps/kryon/terminal` without local
   links; check every locked package against the public index and repeat the
   install into an empty cache. Neither install may change the lock.
3. Re-run `make -C apps/kryon/terminal check zx`, rebuild the native app and
   pass the same ZX image to Linux and Chromium. Verify the unavailable-PTY
   reason, paste, Find after exit, tab lifetime, session restore and opening
   a folder from Explorer on a private display.
4. Commit the public manifest and lock together, push the app revision and
   update its Ziran gitlink. Delete this plan when resolved.
