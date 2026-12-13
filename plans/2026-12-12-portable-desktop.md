# Portable ZX desktop applications

## Terminal package delivery

The verified desktop and Harmony installs use the explicit development link
to `ziran/terminal@6ea9fbf9` and libvterm `679530d`. Keep the link until the
package is public. The app's committed `471d8d1e` lock is unavailable from
the registry. The root SDK workflow can publish the `terminal` group from
the committed gitlink while compiler changes are in progress locally.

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
