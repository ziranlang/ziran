# Portable ZX desktop applications

## Terminal throughput

Profile the VT engine with 100 columns, 30 rows and 5,000 history rows. Feed
`row 0123456789 abcdefghijklmnopqrstuvwxyz` followed by CRLF 10,000 times.
Measure elapsed time, CPU and peak memory. Check key delivery during a
100-line burst, final output after exit, split UTF-8, selection and matching
native and browser replay results. The desktop and Harmony both run the ZX
application. Large output bursts still take several seconds to process.

## Terminal package delivery

The Terminal app has local source commits. Its manifest and lock use a staged
SDK package. Keep them local until the published package can be restored.

1. Verify that the [SDK publisher](../tools/packages/README.md#publishing)
   has made the `modules/terminal` gitlink available in the live index. Use
   the `terminal` group with clean compiler and module inputs. Verify the
   commit and SHA-256 of the immutable manifest.
2. Run `../../../ziran update` and `../../../ziran install` in
   `apps/kryon/terminal` without local links. Check every locked package
   against the public index and repeat the install into an empty cache.
   Verify that neither install changes the lock.
3. Run `make -C apps/kryon/terminal check zx` and rebuild the native app.
   Pass the same ZX image to Linux and Chromium. Verify the unavailable PTY
   explanation in Chromium. In a private display, check paste, Find after
   exit, tab lifetime, session restore and opening a folder from Explorer.
4. Commit the public manifest and lock together. Push the app revision and
   update its Ziran gitlink. Remove completed sections as they land and
   delete the plan when both sections are resolved.
