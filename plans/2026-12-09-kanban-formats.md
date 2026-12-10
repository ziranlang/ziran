# Kanban: the chosen format

The owner chose the folder-of-cards design, used the way a kanban works:

> "if an agent picks up a task in todo it goes to in progress so no other
> agent would touch it because he is not working on it … and it should be
> human readable so i can edit it easily in the text files directly too"

## The board is a folder, the columns are folders, a card is a text file

```text
<project>/.kanban/
  board.txt
  todo/
    mui-in-c.txt
    modules-site-address.txt
  in_progress/
    explorer-port.txt
  waiting/
    kanban-format.txt
  done/
    plan-phase-6b.txt
```

`board.txt`, written by hand:

```text
title: Ziran
profile: harmony
columns: todo "To Do" | in_progress "In Progress" | waiting "Waiting" | done "Done"
```

`in_progress/explorer-port.txt`, a card. You read and edit it in Kate like any note:

```text
Explorer port +kryon @glm-ziran-kryon-apps-explorer !2 due:2026-12-20

Port Explorer to Ziran TSX against modules/ui and modules/mui.

- [x] apps/kryon hierarchy (7308896)
- [ ] places, views and selection
- [ ] trash, watching and thumbnails as C modules

## Log
2026-12-09 21:40 glm-ziran-kryon-apps-explorer: picked up
2026-12-09 21:52 glm-ziran-kryon-apps-explorer: hierarchy pushed 7308896
```

**Card line syntax:**

- The first line is the title, followed by any of these fields:

  | Field | Meaning |
  | --- | --- |
  | `+project` | project or area |
  | `@agent` | who is working on it (an agent or a person) |
  | `#tag` | free label |
  | `!1`–`!3` | priority, 1 is highest |
  | `due:2026-12-20` | due date |
  | `key:value` | anything else, kept as is |

- After a blank line comes the free description.
- `- [ ]` and `- [x]` lines are a checklist, shown as progress on the card.
- `## Log` holds one line per event. Agents append to it, and the app shows it
  as the card's history.

## How the columns keep agents apart

- **The column is the folder.** Moving a card renames its file into another
  column folder. `rename()` is atomic, so a card is always in exactly one
  column, and readers never see it half moved.
- **Picking up a task is the move.** An agent picks up `todo/x.txt` by renaming
  it to `in_progress/x.txt`.
  - If two agents try at the same moment, only one rename succeeds.
  - The other gets "not found", knows someone already took the card, and picks
    the next one. No locks and no coordination are needed.
  - The winner then writes `@itself` on the title line and a `picked up` log
    line.
- **A card in progress belongs to its `@agent`.** Other agents don't edit it.
  They add a note to `todo/` or tell the coordinator instead. The owner can
  edit anything.
- **The owner edits directly in Kate.** Moving a card by hand is moving the file
  in a file manager or with `mv`. The app reloads live: it watches the column
  folders with inotify.
- **Every app or tool write is atomic.** It writes a temporary file in the same
  folder and `rename()`s it over the card, so a reader never sees a partial
  card. Plain Kate saves work too.

## Order and names

- **Order inside a column:** priority (`!1` first), then the due date, then the
  oldest first. To pin a card to the top, give it `!1`. No shared order file
  exists for agents to fight over.
- **File names** are made from the title: lowercase, words joined with `-`,
  `.txt`. A second card with the same name gets `-2`. The file name is the
  card's id.
- **No limits.** A column holds any number of cards. The owner decided this on
  2026-12-09, and neither the module nor the app has WIP limits.
- **Archive:** `done/` cards older than 30 days move to `archive/`. The app does
  this only when asked, never in the background.

## Generic Kanban, Harmony in apps/harmony

The owner, 2026-12-09: the Kanban repository stays super generic, and Harmony's
parts live elsewhere.

- `kryon/kanban` has no Harmony names. Its start and chat controls talk to an
  optional `kanban-agents` service and are hidden when no provider exists. Its
  board UI is published as a package entry.
- `apps/harmony/kanban` (the `harmony/kanban` repository) builds on it and
  provides `kanban-agents` through Harmony's runtime socket. The installed
  `kanban` command is this build.
- `ziran/profiles/` (never tracked) holds local settings only:
  `profiles/harmony/kanban.txt` for the socket path, `profiles/waozi/` for test
  accounts and keys.
- Waiting means the owner's answer is needed, so a Waiting card shows only its
  question. Automated waits stay In Progress with a `waiting for:` reason.

## What gets built

1. **`modules/kanban` (C99)**, the one implementation every frontend uses:
   - read a board, parse cards, and write them back without losing a byte of
     unknown text;
   - pick up a card (`rename` from `todo/` to `in_progress/`, then set `@agent`
     and log it), move, add, done and archive;
   - watch the folders with inotify.

   It has a typed TS entry for the app, and a command-line tool for agents:

   ```text
   kanban add    "mui in C +modules !2"            -> todo/mui-in-c.txt
   kanban pick   mui-in-c @glm-ziran-c-modules-ui  -> in_progress/, or "taken"
   kanban move   mui-in-c waiting
   kanban log    mui-in-c "switch and checkbox ported"
   kanban done   mui-in-c
   kanban list   [column] [--json]
   ```

2. **`apps/kryon/kanban`**, its own `kryon/kanban` repository. A clean TSX
   board on `modules/mui` and `modules/ui`:
   - scrollable columns;
   - cards with chips, priority, due date and checklist progress;
   - drag and drop and keyboard moves;
   - inline editing and a card detail view with its log;
   - filters by project, agent and tag;
   - live reload;
   - opening a project's `.kanban/`, or creating one.

   For development, run it inside Ziran with
   `./ziran run apps/kryon/kanban/kanban.tsx <project>/.kanban`. The desktop
   gets a native build.

3. **`apps/harmony/kanban`**, Harmony's board on the generic app, with the
   `kanban-agents` provider. Harmony itself already reads and writes
   `.kanban/` instead of todo.md and done.md.
