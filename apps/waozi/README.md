# Waozi applications

| Application | Scope | Entry |
| --- | --- | --- |
| [Entity](entity/README.md) | Account identity, profiles and profile pictures | `entity/entity.tsx` |
| [Habits](habits/README.md) | Habit tracking, schedules, entries and statistics | `habits/app.tsx` |
| [Lumi](lumi/README.md) | Guided onboarding and the shared guide application | `lumi/lumi.tsx` |

Each listed product has a separate `waozi-apps/<name>` Gitea repository and a
pinned submodule in this directory. It owns its business rules, screens,
translations and assets. Shared
Material components, system appearance, storage, cryptography, Mesh protocols
and other generic capabilities belong in `modules/`, outside this family.

[Practice](practice/README.md) owns the session format ported from Breeze.

Run checks from the Tao root with `npm run check:habits`, `npm run check:entity`,
and `npm run check:lumi`. Build output stays in ignored
`build/` directories. See each application's README for its current behavior,
public interfaces and porting status.
