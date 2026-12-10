# Waozi apps move to the waozi user

Owner decisions, 2026-12-10: no organization is named `waozi`; that name stays
the owner's user account. Every app in the `waozi-apps` organization moves to
the user's repositories. Where an older `waozi/<app>` repository exists, the new
version becomes new commits on top of the old history, which keeps its tags and
branches. Nothing syncs to GitHub, so GitHub keeps the old versions.

Status: plan only. Nothing below has been executed.

## Step 0: stop GitHub sync for every touched repository

The Build sync list (`/srv/gitea/mirror/primary-repositories`) pushes these
repositories to GitHub daily at 04:00:

- older user repositories that receive new commits: `waozi/auth`,
  `waozi/jungle`, `waozi/shovey`, `waozi/werk`, `waozi/breeze`,
  `waozi/practices`
- organization repositories that change owner: `waozi-apps/dew`,
  `waozi-apps/entity`, `waozi-apps/habits`

Before any push or transfer, the owner of the gitea-ops sync removes those nine
lines (or adds them to the sync's Gitea-only set). Otherwise the next sync run
publishes the new versions to GitHub.

## Per-app actions

History relations were measured on Build on 2026-12-10 from the bare
repositories.

| App in waozi-apps | Older user repository | History | Action |
| --- | --- | --- | --- |
| shovey (677 commits) | waozi/shovey (654, 15 tags) | new contains old | Fast-forward: push `master` and tags into `waozi/shovey` |
| jungle (472, 38 tags) | waozi/jungle (456, 38 tags) | new contains old | Fast-forward: push `master` and tags into `waozi/jungle` |
| auth (7) | waozi/auth (34) | unrelated | Join commit on `waozi/auth` (below) |
| werkzeug (17) | waozi/werk (289, 24 tags) | unrelated | Join commit on `waozi/werk`, then rename `waozi/werk` to `waozi/werkzeug` |
| breeze (13 branches, 129 tags) | none; `waozi/breeze` is a redirect to this repository | same repository | Transfer back to `waozi/breeze` |
| practice (23) | none; `waozi/practices` is Breeze's media, a different project | — | Transfer to `waozi/practice` |
| dew, entity, habits, lumi, diary, taskmgr | none | — | Transfer to `waozi/<name>` |

`kryonlabs/taskmgr` is the older Kryon task manager in another organization; it
is not joined.

### How unrelated histories are joined

Rebasing would change every new commit ID. Package registry entries, submodule
pins and locks name those IDs, so the new commits must keep them. Each join is
one merge commit on the old branch whose result tree is the new version:

```sh
git fetch <new> master:new
git checkout -B master <old>/master
git merge --allow-unrelated-histories --no-commit -s ours new
git read-tree --reset -u new
git commit -m "Continue <app> as the Ziran version"
git push <old> master
```

Both histories stay reachable; old tags and branches are untouched. The new
version's commits keep their IDs, and `master` of the old repository then
points at the join commit.

### Removing the waozi-apps copies

After each user repository is verified (refs, tags, a fresh clone builds), the
fast-forwarded and joined copies (`waozi-apps/shovey`, `jungle`, `auth`,
`werkzeug`) are archived, not deleted, until the owner confirms deletion.
Transferred repositories leave Gitea redirects from their old
`waozi-apps/<name>` URLs. When the organization is empty it can be removed, with
the owner's confirmation.

## Root `.gitmodules`

Eleven submodule URLs change from `https://git.waozi.xyz/waozi-apps/<name>.git`
to `https://git.waozi.xyz/waozi/<name>.git`: habits, entity, lumi, dew, jungle,
werkzeug, shovey, practice, auth, taskmgr and diary. Each checkout then runs
`git remote set-url origin` to the new URL. Gitlink commits do not change.

## Package owner change

The registry owner `waozi-apps` (index generation 13) publishes `diary`,
`entity`, `habits`, `lumi`, `practice` and `taskmgr`. After the move they publish
under the user `waozi` as `waozi/<name>`, starting a new index for that owner.
This is a publisher change and belongs to the publishing coordinator.

Every consumer changes its dependency names from `waozi-apps/<name>` to
`waozi/<name>`, runs `ziran update` and commits `ziran.toml` and `ziran.lock`:
breeze, diary, habits, jungle, practice, shovey and werkzeug. Each package's own
`zx-package.json` name changes the same way.

## Order

1. Remove the nine repositories from the GitHub sync (step 0).
2. Fast-forward shovey and jungle; join auth and werkzeug; rename werk to
   werkzeug.
3. Transfer breeze, practice, dew, entity, habits, lumi, diary and taskmgr.
4. Publish the six packages under `waozi`, then update consumers and locks.
5. Change root `.gitmodules` and checkout remotes; commit in one root change.
6. Archive the remaining `waozi-apps` copies; remove the organization after the
   owner confirms.
