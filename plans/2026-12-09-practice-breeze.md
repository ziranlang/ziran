# Practice as a standalone app, then Breeze: open work

Owner, 2026-12-09: "also starte a task to start protingc pracitecs fulyl as an
app pracitecs and breeze wich uses all the sub apps into one app". Practice is
this lane's app; Diary stays with the coordinator; shared Habits/Entity
contracts are coordinated with it.

## Open

- [ ] **Breeze pin.** Lock on live SDK 7/Waozi 13 packages, check, native
  build, five-tab Xvfb walk and the signed Breeze-to-Habits proof pass. On
  Linux an installed provider with a UI serves its contract only while that
  UI runs, and running providers do not serve an account created after they
  started (Habits/Practice/Diary provider side, reported to the
  coordinator). Coordinator pins the Breeze commit with
  /var/tmp/ziran-breeze-registration.patch.
- [ ] **Practice figure dependencies.** Tai Chi and Workout use the 3D VRM
  figures in standalone Practice and Breeze. Desktop installs carry the
  models in each revision's `assets/figure/`. Both apps still use local
  modules for `SkinnedModel` and glTF loading. Include `ziran/assets` and
  `ziran/gltf` in the Breeze dependency update and verify the embedded
  figures in the Breeze APK on a private emulator.
- [ ] **Tai chi narration reading times and the Dew unlock gate**, matching
  legacy (first three lessons free).
- [ ] **Remaining practices:** astral projection; the workout builder on
  modules/three; narration and voice packs, downloads; achievements; the
  floating window and background sessions.
- [ ] **Device checks.** Moto is reserved by the coordinator for the Habits
  performance worker; verify APKs on a private AVD. Pixel 3a is online again
  (192.168.100.23:38845).
- [ ] **Diary tab.** Coordinator's lane; embedded via the published contract.
- [ ] **Legacy Breeze leftovers.** Inbe, Lists, Photos, Radio, Leaderboard and
  Library have no Ziran apps yet; they stay out of Breeze until their own ports
  exist.
