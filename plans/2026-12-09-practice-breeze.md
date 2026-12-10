# Practice as a standalone app, then Breeze: open work

Owner, 2026-12-09: "also starte a task to start protingc pracitecs fulyl as an
app pracitecs and breeze wich uses all the sub apps into one app". Practice is
this lane's app; Diary stays with the coordinator; shared Habits/Entity
contracts are coordinated with it.

## Done

- Practice repository split (Co-1): waozi-apps/practice master, history kept;
  root submodule landed at 13a1d79.
- Practice dependencies resolved (ba8387b, pushed): ziran.toml [dependencies],
  master-only ziran.lock, zx-package.json with the embedded entry, embedded.tsx,
  .gitignore, BSD LICENSE, android/build.sh external-cache rewrite; verified
  tsc, ziran check, format and the flat build/ outputs (practice.zx, native
  ELF, practice.apk).
- Practice parity port (ac888f1, pushed): full WHM runner (breath machine,
  hold counter, Breath action, exit dialog with completed rounds), results
  screen (metrics, moods, guest unsaved note), meditation runner (timer,
  extend buttons, config dialog, exit flow), patterns runner (phase machine,
  presets, custom ratios, duration), settings store, session docs in the
  legacy format, Entity account/storage like Habits, home cards with kind,
  subtitle, metadata and start actions, ten-language catalogs. Fixed the
  home key builder to the catalog names (wim_hof/sun_salutation/tai_chi).
  Verified tsc, ziran check (app + embedded), format, and rebuilt practice.zx
  + native ELF + practice.apk in the flat build/ (APK via the documented
  ziran link/unlink of modules/audio; registry bundle still lacks
  android_sink.h). Private-Xvfb GUI flow verified with dummy accounts:
  home, WHM breathe/hold/results/history empty state, meditation and
  patterns runners plus exit dialogs, guest sessions never saved.
- Sun salutation stage (d6a780b, pushed): salutation rules engine (12
  steps, plank breaths, repeat step, per-pose seconds), runner with
  intro/rounds/closing, live Customize dialog (rounds, first/last seconds,
  character) writing settings live, results repetitions and duration,
  shared stepper control extracted for WHM, ten-language catalogs.
  GUI-verified on private Xvfb with dummy guest data: home cards with
  exact durations, intro, poses and cues, round transitions (repeat step
  labeled Step 2), live-apply (Rounds 2->3 wrote sun_rounds=3 and the
  running session finished 2m 30s exactly), Character toggle 0<->1,
  Pause freezes the ring pixel-identically and Resume advances, Back/Skip
  step exactly one pose, exit dialog Cancel keeps the session and Exit
  returns home. Exit-dialog fixes included: Exit danger tone (mui-error)
  and visible Cancel (.practice-dialog-actions .mui-text rule) after the
  Cancel was pixel-verified invisible (white-on-white); rebuild
  verification pending.

## Open

- [ ] **Practice embedded reshape.** The published embedded entry must be a
  presentation-only thin client over the installed Practice service's
  xyz.waozi.habits.links v1 session (no documents("practice") persistence in
  the host sandbox). Blocked on the links wire codec exports through the
  waozi-apps/habits links package (coordinator deferred until after the Habits
  handover).
- [ ] **Practice publication.** Publish waozi-apps/practice (embedded entry)
  via zxpm or the coordinator's cohort publish, then refresh consumers' locks.
- Root gitlink landed: the coordinator pinned the root at 4ea3cc8 (Practice
  ac888f1).
- Moto e6 play (ZE2223BQZT, USB): practice.apk installed (adb Success),
  launched via com.ziran.app.ZxActivity, pid stable, home renders translated
  with the guest account line; no crash log for the app pid. Pixel 3a
  (desktop-pixel) is not connected (registry state missing); install there
  when it is back.
- [ ] **Staged ports (coordinator order, each stage pushed with the hash
  reported):** next tai chi (legacy refs legacy/waozixyz
  modules/practices/app/src/native/tai_chi/ + apps/breeze
  src/practices/tai_chi/tai_chi_session.zi; activity 4, primary seconds,
  results duration view, same pattern as salutation); then astral
  projection and the workout builder using modules/three; narration and
  voice packs, downloads and the Dew unlock; achievements; the floating
  window and background sessions.
- [ ] **Breeze repository.** Create waozi-apps/breeze and seed the shell
  (mui tabs in the title area, Entity profile/account embedding, Lumi guide
  persisted via documents("breeze"), generic installed-service transport ready
  to bind habits/practice presentation entries when published).

- [ ] **Salutation rebuild batch (blocked on the official Habits links
  cohort):** published habits latest still pins Storage1cb610c vs SDK
  Storage45c5983, so checkout ./ziran update conflicts and no rebuild or
  re-lock is possible; Diary lane owns that publish. When it lands:
  re-lock, verify the Exit danger tone and visible Cancel visually,
  rebuild practice.zx + native ELF + APK in the flat build/, install on
  the Moto, and publish/refresh consumer locks.
- [ ] **Breeze builds.** .zx, Linux native and Android APK with the flat
  build/ rule and an external cache; reminders on Android through the
  ziran/host/alarms service descriptor.
- [ ] **Verification.** Private-Xvfb GUI checks with dummy accounts for both
  apps; APK install checks on the Pixel 3a (192.168.100.23:39595) and the Moto
  at verified milestones.
- [ ] **Habits tab.** Waits for installed Habits owner services (records
  read/commit, account.read, entity.events, sync) plus the published embedded
  entry; wire only via connectServices(call).
- [ ] **Diary tab.** Coordinator's lane; embed once Diary's package exposes
  the embedding entry.
- [ ] **Legacy Breeze leftovers.** Inbe, Lists, Photos, Radio, Leaderboard and
  Library have no Tao apps yet; they stay out of Breeze until their own ports
  exist.
