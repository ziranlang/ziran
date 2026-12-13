# Breeze notification indicator and tray module

Owner, 2026-12-13: Breeze is missing the notification indicator of the original
Inner Breeze; build it as a proper OS module, then improve the other missing
parts.

## Open

- [ ] **ziran/tray module.** Portable C client validating requests, Linux
  provider with a StatusNotifierItem and a com.canonical.dbusmenu menu on a
  private session-bus connection and its own GLib thread. Menu activations
  wake the UI loop through `ZxRuntime.wake`; the app drains them with
  `trayEvents`. Icon from PNG bytes (GdkPixbuf, several sizes). Reports
  `visible` only while a StatusNotifierHost accepts the item. Public repo
  `ziran/tray`, submodule under `modules/tray`.
- [ ] **Window hook.** `platform_window_visible(int)` in `src/platform.h`
  (X11 withdraw/map-raise, Love stub), called by the tray provider for
  hide-to-tray.
- [ ] **Breeze indicator.** Status title (running practice), Show/Hide Breeze,
  Start practice submenu (Practice `startExercise`), today's habits with
  check marks (Habits `todayChoices`/`checkInToday`), Quit. Closing the window
  hides Breeze while the indicator is visible, otherwise quits. Ten locales.
- [ ] **Desktop notifications** (habit reminders, session complete) through
  org.freedesktop.Notifications, after the indicator lands.
- [ ] **Remaining legacy parts.** Desktop break reminders (idle time), Photos,
  Leaderboard have no ports yet.
