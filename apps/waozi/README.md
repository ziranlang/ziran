# Waozi applications

| Application | Scope | Entry |
| --- | --- | --- |
| [Apps](apps/README.md) | Shared catalog, launcher and action tiles for Breeze and Werkzeug, with a standalone Android host | `apps/app.tsx` |
| [Arcade](arcade/README.md) | Game launcher with Shovey, its level editor and signed game downloads | `arcade/main.lua` |
| [Auth](auth/README.md) | Two-factor codes (TOTP) with QR import, used inside Werkzeug | `auth/src/app.tsx` |
| [Breeze](breeze/README.md) | Customizable Apps launcher, Practice, Habits, Diary, Lumi, Lists, Library and Android Radio | `breeze/app.tsx` |
| [Diary](diary/README.md) | Daily journal with Markdown, attachments and private account sync | `diary/app.tsx` |
| [Entity](entity/README.md) | Account identity, profiles and profile pictures | `entity/entity.tsx` |
| [Habits](habits/README.md) | Habit tracking, schedules, entries and statistics | `habits/app.tsx` |
| [Jungle](jungle/README.md) | Jungle Academy learning games for babies and toddlers, in 3D rooms | `jungle/app.tsx` |
| [Lumi](lumi/README.md) | Guided onboarding and the shared guide application | `lumi/lumi.tsx` |
| [Shovey](shovey/README.md) | Tile puzzle game with Classic, Island and a level editor | `shovey/main.lua` |
| [Task Manager](taskmgr/README.md) | Live processes, CPU and memory graphs, run and end tasks, used inside Werkzeug | `taskmgr/src/app.tsx` |
| [Voyki](voyki/README.md) | The classic first window: a Lua game starter greeting the player | `voyki/main.lua` |

Each listed product has a separate Gitea repository and a
pinned submodule in this directory. It owns its business rules, screens,
translations and assets. Shared
Material components, system appearance, storage, cryptography, Mesh protocols
and other generic capabilities belong in `modules/`, outside this family.

[Practice](practice/README.md) owns the session format ported from Breeze.
[Grants](grants/README.md) handles purchases and download grants for apps
that use Dew.

Run `ziran install` in the app directory before checking or building it.
Declare its dependencies in `ziran.toml` and use `ziran update` to refresh
its committed `ziran.lock`.

Run checks from the Ziran root with `npm run check:habits`, `npm run check:entity`,
`npm run check:lumi` and `npm run check:jungle`. Jungle is pinned as a shallow
submodule because its repository carries large artwork history. Build output stays in ignored
`build/` directories. See each application's README for its current behavior,
public interfaces and porting status.
