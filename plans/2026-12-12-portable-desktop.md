# Portable ZX desktop applications

The [TSX and CSS guide](../docs/ui-components.md#use-a-desktop-service) covers
app authoring, the [directory](../examples/desktop/main.tsx) and
[terminal](../examples/terminal/main.tsx) examples, and the Linux and browser
capabilities. Keep the remaining work here until the two applications can be
restored from the public SDK and verified together.

## Terminal throughput

Keep the legacy implementation available for comparison. With the workload
below on this host, the native Terminal took 290 seconds and peaked at
276 MiB. The legacy app took about one second. The display-free ZX engine
took 59 seconds for ingestion alone. Address both parsing and painting before
retiring the old code. Measure allocation and collection in the scrollback
path separately from exporting cells and updating the surface. Keep one VT
implementation in portable ZX.

For the comparison use 100 columns, 30 rows and 5,000 history rows. Feed
`row 0123456789 abcdefghijklmnopqrstuvwxyz` followed by CRLF 10,000 times.
Measure elapsed time, CPU and peak memory. Also time delivery of a key to
the PTY during a 100-line burst. Preserve bounded input latency, final output
on exit, split UTF-8, selection and identical replay results on both hosts.

## Package delivery

The two app repositories have local source commits. Their manifests and
locks currently resolve against staged SDK artifacts. Preserve the source
commits and the existing Explorer developer links during publication.

1. Publish the module gitlinks from `master` through the SDK publisher.
   Group `explorer` contains namespace, desktop, clipboard, process and its
   exact Kanban peer. Group `terminal` contains terminal. Verify each
   immutable manifest against the live registry index. The
   [publication procedure](../tools/packages/README.md) requires a clean
   compiler and clean module inputs.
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
