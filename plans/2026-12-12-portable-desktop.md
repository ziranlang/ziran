# Portable ZX desktop applications

The [TSX and CSS guide](../docs/ui-components.md#use-a-desktop-service) covers
app authoring, the [directory](../examples/desktop/main.tsx) and
[terminal](../examples/terminal/main.tsx) examples, and the Linux and browser
capabilities. Keep the remaining work here until the two applications can be
restored from the public SDK and verified together.

## Terminal throughput before retiring legacy code

Keep the legacy implementation available. It takes about one second for the
workload below. On a private display the native ZX app took 19.1 seconds
elapsed and 14.8 seconds of CPU, with 165 MiB peak memory. A key reached the
PTY in 27 ms during a burst. Two interleaved runs per version on the same
display-free ZX runner averaged 8.1 CPU seconds for input and the first frame,
down from 18.5. Profile PTY transport and frame scheduling to close the
remaining gap. Keep VT behavior in portable ZX.

For the comparison use 100 columns, 30 rows and 5,000 history rows. Feed
`row 0123456789 abcdefghijklmnopqrstuvwxyz` followed by CRLF 10,000 times.
Measure elapsed time, CPU and peak memory. Also time delivery of a key to
the PTY during a 100-line burst. Preserve bounded input latency, final output
on exit, split UTF-8, selection and identical replay results on both hosts.

## Package delivery

The two app repositories have local source commits. Their manifests and
locks currently resolve against staged SDK artifacts. Preserve the source
commits and the existing Explorer developer links during publication.

1. Verify that the [SDK publisher](../tools/packages/README.md#publishing)
   has made the six `master` gitlinks available in the live index. Check the
   commit and SHA-256 of every immutable manifest. The `desktop` group covers
   namespace, desktop, clipboard, process, Kanban and terminal. Use `terminal`
   alone when only its pin has advanced. Publication requires clean compiler
   and module inputs.
2. In `apps/kryon/explorer` and `apps/kryon/terminal`, run `../../../ziran update`
   and `../../../ziran install` with no local links. Verify a second restore to
   an empty SDK cache with each lockfile unchanged. Do not commit a lockfile
   generated against local staging packages.
3. Check the installed declarations and both TSX entries. Run
   `make -C apps/kryon/terminal check zx` and build both native applications.
   Pass each app's exact ZX bytes to Linux and Chromium. Verify folder creation
   in the browser and the explanation for unavailable shell actions. On a
   private display, verify watched panes, binary moves, Trash and restore,
   file exchange, independent windows, opening Terminal in the chosen folder,
   paste, Find, tab lifetime and session restore. Restore the developer links
   after the verification runs.
4. Commit each app's manifest and verified lock together, push the app
   revisions and update their Ziran gitlinks. Remove completed sections as
   they land and delete the plan when both sections are resolved.
