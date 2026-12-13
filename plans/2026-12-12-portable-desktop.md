# Portable ZX desktop applications

## Terminal throughput before retiring legacy code

Keep the legacy implementation available. It takes about one second for the
workload below. The native ZX app took 7.55 seconds elapsed and 6.55 seconds
of CPU with 165 MiB peak memory on a private display. A key reached the PTY
in 26 ms during a burst. The display-free ZX runner averaged 5.70 CPU seconds
for input and the first frame. Profile the remaining work in the portable VT
engine, especially copying rows into history, before changing PTY scheduling.

For the comparison use 100 columns, 30 rows and 5,000 history rows. Feed
`row 0123456789 abcdefghijklmnopqrstuvwxyz` followed by CRLF 10,000 times.
Measure elapsed time, CPU and peak memory. Also time delivery of a key to
the PTY during a 100-line burst. Preserve bounded input latency, final output
on exit, split UTF-8, selection and identical replay results on both hosts.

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
