# Portable ZX desktop applications

## Terminal package delivery — blocked on registry publish

The portable engine, controller, view and app are verified locally; the app's
manifest and lock use the staged SDK package and stay local until the registry
publish lands. Verified pins: `ziran/terminal@471d8d1e`, manifest
`215fbdd2…`, engine `df26266c…`, terminal `baf47cc5…`, view `8a9edd3d…`.

Everything below waits on the
[SDK publisher](../tools/packages/README.md#publishing) making the
`modules/terminal` gitlink available in the live index (`terminal` group,
clean compiler and module inputs). Note the module fork is already ahead
(master `7c7a207`); the coordinator decides whether to re-stage before
publishing.

1. Publish and verify the commit and immutable manifest SHA-256 in the public
   index.
2. `ziran update` + `ziran install` in `apps/kryon/terminal` without local
   links; check every locked package against the public index and repeat the
   install into an empty cache. Neither install may change the lock.
3. `make -C apps/kryon/terminal check zx`, rebuild the native app and pass
   the same ZX image to Linux and Chromium. Verify the unavailable-PTY
   reason, paste, Find after exit, tab lifetime, session restore and opening
   a folder from Explorer on a private display.
4. Commit the public manifest and lock together, push the app revision and
   update its Ziran gitlink. Delete this plan when both sections are resolved.
