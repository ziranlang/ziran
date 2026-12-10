# Practice as a standalone app, then Breeze: open work

Owner, 2026-12-09: "also starte a task to start protingc pracitecs fulyl as an
app pracitecs and breeze wich uses all the sub apps into one app". Practice is
this lane's app; Diary stays with the coordinator; shared Habits/Entity
contracts are coordinated with it.

## Done

- Practice repository split, dependency resolution and the parity port
  (waozi-apps/practice master: 13a1d79, ba8387b, ac888f1): standalone app with
  Entity account/storage, WHM, meditation and patterns runners, settings,
  home, results, ten-language catalogs; verified tsc, ziran check and format
  and the flat build/ outputs.
- Sun salutation stage (d6a780b) with the exit-dialog danger tone and visible
  Cancel fixes (7e8cf8e workout title); gen-8 re-lock (3e035b5: habits
  6588432a, audio 2fb16da, records 38879ade). Rebuild verified after the
  runtime fixes landed: the native ELF links with
  PKG_CONFIG_PATH=/home/wao/.local/lib/pkgconfig, .zx and APK rebuilt, Moto
  install verified (exit dialog, cards, guest home).
- Embedded reshape (bb47a1e, pushed): the published embedded entry is the
  Diary-style thin panel over the installed Practice service's
  xyz.waozi.habits.links v1 session through ziran/app/installed
  (createPracticeTab plus App; targets and saved sessions only; no
  documents("practice") persistence in the host sandbox). zx-package
  dependencies slimmed to the entry set, ziran/app ad9195f locked,
  practice_links_unavailable and practice_links_empty added to the ten
  catalogs, README documents the consumer import. Verified tsc, ziran check
  app+embedded and prettier; practice.zx, native ELF and practice.apk rebuilt
  flat; APK installed on the Moto (Success), guest home renders.

## Open

- [ ] **Practice publication.** Publish waozi-apps/practice bb47a1e (embedded
  entry) via the coordinator's cohort publish, then refresh consumers' locks;
  the canonical root gitlink stays with the coordinator.
- [ ] **Staged ports (coordinator order, each stage pushed with the hash
  reported):** next tai chi (legacy refs legacy/waozixyz
  modules/practices/app/src/native/tai_chi/ plus apps/breeze
  src/practices/tai_chi/tai_chi_session.zi; activity 4, primary seconds,
  results duration view, same pattern as salutation); then astral projection
  and the workout builder using modules/three; narration and voice packs,
  downloads and the Dew unlock; achievements; the floating window and
  background sessions.
- [ ] **Breeze repository.** Create waozi-apps/breeze and seed the shell
  (mui tabs in the title area, Entity profile/account embedding, Lumi guide
  persisted via documents("breeze"), one shared account and storage identity,
  each published sub-app embedded through its public embedding contract).
- [ ] **Breeze builds.** .zx, Linux native and Android APK with the flat
  build/ rule and an external cache; reminders on Android through the
  ziran/host/alarms service descriptor.
- [ ] **Verification.** Private-Xvfb GUI checks with dummy accounts for both
  apps; APK install checks on the Pixel 3a (192.168.100.23:39595, currently
  offline) and the Moto at verified milestones.
- [ ] **Habits tab.** Waits for installed Habits owner services (records
  read/commit, account.read, entity.events, sync) plus the published embedded
  entry; wire only via connectServices(call).
- [ ] **Diary tab.** Coordinator's lane; embed once Diary's package exposes
  the embedding entry.
- [ ] **Legacy Breeze leftovers.** Inbe, Lists, Photos, Radio, Leaderboard and
  Library have no Tao apps yet; they stay out of Breeze until their own ports
  exist.
