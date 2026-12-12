# Apps

Apps provides an embeddable launcher and a standalone Android application. It lives beside its hosts in the Ziran
checkout. The host supplies the exact visible catalog, stable IDs, localized
names, artwork, layout and routing. The shared components perform no app discovery, routing,
storage, account lookup or network access.

- `catalog.ts` orders known pins, removes duplicates and filters by name,
  detail or ID. Passing no pins gives one ungrouped catalog. An empty pin
  list is an explicit user choice.
- `tiles.tsx` provides `appTiles` for a host that already owns its dashboard.
  Pass the visible items, column count, CSS classes, a unique ID prefix, a
  content renderer and an open callback. Optional actions sit beside the
  launch button so editing a tile cannot also launch it.
- `launcher.tsx` provides `Apps` with a heading, list or grid, optional
  search, grouping, detail, layout switching, controls and slots above search
  and below the catalog. The host keeps its query and selected layout across
  visits. Supply a width in pixels after subtracting host padding.

[Breeze](../breeze/launcher.tsx) uses the complete launcher and owns account
preferences, app availability, pin editing and bottom navigation.
[Werkzeug](../werkzeug/host/home.tsx) uses the tile renderer for Mini Home and
pinned tools. Its dashboard retains tool-specific widgets, previews and editing.
Importing `tiles` alone does not pull in the full launcher or its stylesheet.

The standalone [Android host](app.tsx) lists installed copies of Habits,
Practice, Lumi, Diary and Entity using their system launcher entries. It opens them
as separate applications. Only the host requests package visibility.
In this source checkout run `../../../ziran install` in `apps/waozi/apps`, then
`../../../ziran link ziran/app "$PWD/../../../modules/app"` for Android launcher discovery.
Build from the SDK root with `sh apps/waozi/apps/android/build.sh build`.
